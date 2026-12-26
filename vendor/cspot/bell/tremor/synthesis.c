/* Single-precision synthesis for the 256 and 2048 blocks; the other sizes go through the
 * integer transform. With TREMOR_BLOOD the kernels come from experiments/blood/vorbis.s,
 * written in Blood; the C ones give the same samples. */
#include <string.h>
#include <stdlib.h>
#include "ivorbiscodec.h"
#include "os.h"
#include "misc.h"
#include "mdct.h"
#include "synthesis.h"

extern void mdct_backward_int(int n,DATA_TYPE *in);

/* One sample: 1.5*2^23 leaves the rounded value in the low bits. The quarter keeps every
 * sample within one step of the integer decoder, which rounds down. */
static inline ogg_int16_t clip(ogg_int32_t i){
  if(i<0x4B400000-32768)i=0x4B400000-32768;
  if(i>0x4B400000+32767)i=0x4B400000+32767;
  return (ogg_int16_t)i;
}
static inline ogg_int16_t sample(float v){
  union{float f;ogg_int32_t i;}u;u.f=v-0.25f+12582912.0f;
  return clip(u.i);
}

#ifdef TREMOR_BLOOD
/* Separate, valid buffers: the kernels rely on it as `restrict` ones do. */
extern void bl_back_long(float *x,float *z);
extern void bl_back_short(float *x,float *z);
extern void bl_lap_long(const float *l,const float *r,ogg_int16_t *out);
extern void bl_lap_short(const float *l,const float *r,ogg_int16_t *out);
extern ogg_uint32_t bl_floor(const floor_posts *posts,ogg_int32_t *d,ogg_uint32_t n);
#define back_long(x) bl_back_long(x,zz)
#define back_short(x) bl_back_short(x,zz)
#define lap_long bl_lap_long
#define lap_short bl_lap_short
#define floor_curve bl_floor
#define INL static inline __attribute__((always_inline))
#else
#include "synthesis_tables.h"
#define INL static inline __attribute__((always_inline))
#define H 0.707106781f
/* Forward radix-8 butterfly on ar[],ai[]: results in b..  */
#define FFT8 \
  float a0r=x0r+x4r,a0i=x0i+x4i,a4r=x0r-x4r,a4i=x0i-x4i; \
  float a2r=x2r+x6r,a2i=x2i+x6i,a6r=x2r-x6r,a6i=x2i-x6i; \
  float b0r=a0r+a2r,b0i=a0i+a2i,b2r=a0r-a2r,b2i=a0i-a2i; \
  float c0r=a4r+a6i,c0i=a4i-a6r,c2r=a4r-a6i,c2i=a4i+a6r; \
  float a1r=x1r+x5r,a1i=x1i+x5i,a5r=x1r-x5r,a5i=x1i-x5i; \
  float a3r=x3r+x7r,a3i=x3i+x7i,a7r=x3r-x7r,a7i=x3i-x7i; \
  float b1r=a1r+a3r,b1i=a1i+a3i,b3r=a1r-a3r,b3i=a1i-a3i; \
  float c1r=a5r+a7i,c1i=a5i-a7r,c3r=a5r-a7i,c3i=a5i+a7r; \
  float d1r=(c1r+c1i)*H,d1i=(c1i-c1r)*H,d3r=(c3i-c3r)*H,d3i=(c3r+c3i)*H; \
  float y0r=b0r+b1r,y0i=b0i+b1i,y4r=b0r-b1r,y4i=b0i-b1i; \
  float y2r=b2r+b3i,y2i=b2i-b3r,y6r=b2r-b3i,y6i=b2i+b3r; \
  float y1r=c0r+d1r,y1i=c0i+d1i,y5r=c0r-d1r,y5i=c0i-d1i; \
  float y3r=c2r+d3r,y3i=c2i-d3i,y7r=c2r-d3r,y7i=c2i+d3i;
/* n = 4 * points, rot = e^(i pi (j + J m + 1/8) / L), tw = e^(2 i pi j m / points). */
INL void first(int points,const float *restrict in,float *restrict z,const float *restrict rot,const float *restrict tw){
  int j,s=points/8,top=2*points-1;
  for(j=0;j<s;j++){
#define IN(m) float p##m=in[2*(j+s*m)],q##m=in[top-2*(j+s*m)],x##m##r=p##m*rot[2*m]+q##m*rot[2*m+1],x##m##i=q##m*rot[2*m]-p##m*rot[2*m+1];
    IN(0)IN(4)IN(2)IN(6)IN(1)IN(5)IN(3)IN(7)
    FFT8
    z[2*j]=y0r;z[2*j+1]=y0i;
#define TW(m,w) z[2*(j+s*m)]=y##m##r*w[2*m-2]+y##m##i*w[2*m-1];z[2*(j+s*m)+1]=y##m##i*w[2*m-2]-y##m##r*w[2*m-1];
    TW(1,tw)TW(2,tw)TW(3,tw)TW(4,tw)TW(5,tw)TW(6,tw)TW(7,tw)
    rot+=16;tw+=14;
  }
}
INL void middle(float *restrict z,const float *restrict tw){
  int j,s=8;
  for(j=0;j<8;j++){
#define LD(m) float x##m##r=z[2*(j+s*m)],x##m##i=z[2*(j+s*m)+1];
    LD(0)LD(1)LD(2)LD(3)LD(4)LD(5)LD(6)LD(7)
    FFT8
    z[2*j]=y0r;z[2*j+1]=y0i;
    TW(1,tw)TW(2,tw)TW(3,tw)TW(4,tw)TW(5,tw)TW(6,tw)TW(7,tw)
    tw+=14;
  }
}
/* left[i] = D[L-1-i], right[i] = -D[i]. */
INL void group(int points,int k,const float *restrict z,float *restrict left,float *restrict right,const float *restrict rot){
  int top=2*points-1;
  const int j=0;
  { const int s=1; LD(0)LD(1)LD(2)LD(3)LD(4)LD(5)LD(6)LD(7)
  FFT8
#define LO(m) left[2*k+2*S*m]=y##m##r*rot[2*m+1]-y##m##i*rot[2*m];right[2*k+2*S*m]=-(y##m##r*rot[2*m]+y##m##i*rot[2*m+1]);
#define HI(m) left[top-2*k-2*S*m]=y##m##r*rot[2*m]+y##m##i*rot[2*m+1];right[top-2*k-2*S*m]=y##m##i*rot[2*m]-y##m##r*rot[2*m+1];
#define S (points/8)
  LO(0)LO(1)LO(2)LO(3)HI(4)HI(5)HI(6)HI(7) }
}
static __attribute__((noinline)) void back_long(float *out,float *zz){
  int a,b;
  first(512,out,zz,rot1024,tw512);
  for(a=0;a<8;a++)middle(zz+128*a,tw64);
  for(b=0;b<8;b++)for(a=0;a<8;a++)group(512,a+8*b,zz+128*a+16*b,out,out+512,rot1024+16*(a+8*b));
}
static __attribute__((noinline)) void back_short(float *out,float *zz){
  int a;
  first(64,out,zz,rot128,tw64);
  for(a=0;a<8;a++)group(64,a,zz+16*a,out,out+64,rot128+16*a);
}

INL void lap(const float *restrict l,const float *restrict r,ogg_int16_t *restrict out,const float *restrict win,int n){
  int i,k;
  for(i=0;i<n;i+=4)
    for(k=i;k<i+4;k++){
      float a=win[n-1-k],b=win[n+k];
      out[2*(n-1-k)]=sample(r[k]*b+l[k]*a);
      out[2*(n+k)]=sample(r[k]*a-l[k]*b);
    }
}
static __attribute__((noinline)) void lap_long(const float *l,const float *r,ogg_int16_t *out){lap(l,r,out,win2048,512);}
static __attribute__((noinline)) void lap_short(const float *l,const float *r,ogg_int16_t *out){lap(l,r,out,win256,64);}

/* The line is y0 +- floor(rise*i/run), exact with 24 fractional bits while i and run stay
 * below 4096. The top byte is always a valid level, whatever the file says. */
INL void segment(float *restrict d,int n,ogg_uint32_t run,int y0,int y1){
  const ogg_int32_t *restrict q=(const ogg_int32_t *)d;
  int up=y1>=y0,rise=up?y1-y0:y0-y1;
  ogg_uint32_t slope=run?(((ogg_uint32_t)rise<<24)+run-1)/run:0;
  ogg_uint32_t step=up?slope:-slope,at=up?(ogg_uint32_t)y0<<24:(ogg_uint32_t)y0<<24|0xffffff;
#define PUT(i) d[i]=(float)q[i]*level[at>>24];at+=step;
  for(;n>=4;n-=4,d+=4,q+=4){PUT(0)PUT(1)PUT(2)PUT(3)}
  for(;n>0;n--,d++,q++){PUT(0)}
}
static __attribute__((noinline)) int floor_curve(const floor_posts *posts,ogg_int32_t *d,int n){
  int x0=0,y0=posts->v[0]&255;ogg_uint32_t k;
  for(k=1;k<posts->count;k++){
    int x1=posts->v[k]>>8,y1=posts->v[k]&255,end=x1<n?x1:n;
    if(x0<end)segment((float *)d+x0,end-x0,x1-x0,y0,y1);
    x0=x1;y0=y1;
  }
  return x0<n?x0:n;
}
#endif

void synthesis_floor(const floor_posts *posts,ogg_int32_t *d,int n,int tail){
  float *out=(float *)d;int j;
  for(j=floor_curve(posts,d,n);j<n;j++)out[j]=(float)d[j]*(float)tail;
}
void synthesis_to_float(ogg_int32_t *d,int n){
  float *out=(float *)d;int j;
  for(j=0;j<n;j++)out[j]=(float)d[j];
}

void mdct_backward(int n,DATA_TYPE *in){
  float *out=(float *)in;
  /* On the stack: the hardware test may decode while a song still does. */
  if(n==2048||n==256){
    float zz[1024] __attribute__((aligned(64)));
    if(n==2048)back_long(out,zz);else back_short(out,zz);
  }else{
    float *t=(float *)alloca(n);int i;
    for(i=0;i<n/2;i++){float v=out[i];in[i]=v>2e9f?2000000000:v>-2e9f?(ogg_int32_t)v:-2000000000;}
    mdct_backward_int(n,in);
    for(i=0;i<n/4;i++){float l=in[2*i],r=in[2*i+1];t[i]=r;out[i]=l;}
    memcpy(out+n/4,t,n);
  }
}
void mdct_shift_right(int n,DATA_TYPE *in,DATA_TYPE *right){memcpy(right,in+(n>>2),n);}

#define Q (1.0f/2147483648.0f/512.0f)

/* A block outside the overlap, forwards or backwards: four samples together, since each
 * float operation takes the FPU five cycles. */
INL ogg_int16_t *alone(const float *v,int by,float scale,ogg_int16_t *out,int step,int n){
  const float q=0.25f,c=12582912.0f;
  for(;n>=4;n-=4,v+=4*by,out+=4*step){
    union{float f;ogg_int32_t i;}a,b,d,e;
    a.f=v[0]*scale;b.f=v[by]*scale;d.f=v[2*by]*scale;e.f=v[3*by]*scale;
    a.f-=q;b.f-=q;d.f-=q;e.f-=q;
    a.f+=c;b.f+=c;d.f+=c;e.f+=c;
    out[0]=clip(a.i);out[step]=clip(b.i);out[2*step]=clip(d.i);out[3*step]=clip(e.i);
  }
  for(;n>0;n--,v+=by,out+=step)*out=sample(*v*scale);
  return out;
}

void mdct_unroll_lap(int n0,int n1,int lW,int W,DATA_TYPE *in,DATA_TYPE *right,LOOKUP_T *w0,LOOKUP_T *w1,ogg_int16_t *out,int step,int start,int end){
  const float *l=(const float *)in,*r=(const float *)right;
  int n=lW&&W?n1:n0,m=n>>2,plain=(n1>>2)-(n0>>2),i;
  const LOOKUP_T *w=lW&&W?w1:w0;
  if(lW&&!W){ /* long to short: the old block alone first */
    i=end<plain?end:plain;
    out=alone(r+(n1>>2)-1-start,-1,1.0f/512,out,step,i-start);
    start-=plain;end-=plain;if(start<0)start=0;
  }
  if(start==0&&end>=2*m&&step==2&&(n==2048||n==256)){
    if(n==2048)lap_long(l,r,out);else lap_short(l,r,out);
    out+=4*m;
  }else{
    for(i=start;i<end&&i<m;i++){*out=sample(r[m-1-i]*((float)w[2*m-1-i]*Q)+l[m-1-i]*((float)w[i]*Q));out+=step;}
    for(i=start>m?start-m:0;i<end-m&&i<m;i++){*out=sample(r[i]*((float)w[m-1-i]*Q)-l[i]*((float)w[m+i]*Q));out+=step;}
  }
  start-=2*m;end-=2*m;if(start<0)start=0;
  if(!lW&&W)alone(l+m+start,1,-1.0f/512,out,step,(end<plain?end:plain)-start);
}
