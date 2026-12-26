#include "Ambient.h"
#include <algorithm>

namespace {
constexpr int Cells=8;
// Uniform cubic B-spline weights over 256, for t in sixteenths. It never
// overshoots and has no visible cell edges, unlike the GE's bilinear filter.
void weights(int t,int w[4]){
    int u=16-t;
    w[0]=u*u*u*256/(6*4096);
    w[3]=t*t*t*256/(6*4096);
    w[1]=(3*t*t*t-6*16*t*t+4*4096)*256/(6*4096);
    w[2]=256-w[0]-w[1]-w[3];
}
constexpr uint8_t Bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
}

void Ambient::wash(const uint8_t *rgba,int w,int h,uint32_t *out){
    // Mean colour of each cell, 8.4 fixed point.
    int cell[Cells][Cells][3];
    for(int cy=0;cy<Cells;cy++)for(int cx=0;cx<Cells;cx++){
        int x0=cx*w/Cells,x1=(cx+1)*w/Cells,y0=cy*h/Cells,y1=(cy+1)*h/Cells,sum[3]={};
        for(int y=y0;y<y1;y++){
            const uint8_t *p=rgba+(y*w+x0)*4;
            for(int x=x0;x<x1;x++,p+=4){sum[0]+=p[0];sum[1]+=p[1];sum[2]+=p[2];}
        }
        int n=(x1-x0)*(y1-y0);
        for(int c=0;c<3;c++)cell[cy][cx][c]=sum[c]*16/n;
    }
    // Text sits on this: the brightest channel ends near a quarter of full.
    int peak=16;
    for(auto &row:cell)for(auto &p:row)for(int v:p)peak=std::max(peak,v);
    int scale=std::min(256,72*16*256/peak);
    // Rows first, 8.4 values for each output column.
    int line[Cells][Width][3];
    for(int x=0;x<Width;x++){
        int k[4];weights(x*Cells*16/Width%16,k);int base=x*Cells/Width-1;
        for(int y=0;y<Cells;y++)for(int c=0;c<3;c++){
            int v=0;for(int i=0;i<4;i++)v+=cell[y][std::clamp(base+i,0,Cells-1)][c]*k[i];
            line[y][x][c]=v>>8;
        }
    }
    for(int y=0;y<Height;y++){
        int k[4];weights(y*Cells*16/Height%16,k);int base=y*Cells/Height-1;
        const int (*r[4])[3];for(int i=0;i<4;i++)r[i]=line[std::clamp(base+i,0,Cells-1)];
        int shade=scale*(256-y)/256;                       // darker towards the bottom
        for(int x=0;x<Width;x++){
            uint32_t pixel=0xff000000;int dither=Bayer[y&3][x&3]*16;
            for(int c=0;c<3;c++){
                int v=(r[0][x][c]*k[0]+r[1][x][c]*k[1]+r[2][x][c]*k[2]+r[3][x][c]*k[3])>>8;   // 8.4
                v=(v*shade>>4)+14*256;                      // 8.8, over a charcoal floor
                pixel|=uint32_t(std::min(255,(v+dither)>>8))<<(c*8);
            }
            *out++=pixel;
        }
    }
}
