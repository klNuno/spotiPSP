// Runs a static Allegrex ELF and estimates its cycles on a PSP at 333 MHz.
//
// PPSSPP charges one cycle per instruction and has no caches, so it cannot say
// whether a change helps the real CPU. This model adds the two 16 KiB 2-way
// caches with 64-byte lines, the multiplier latency, the load-use stall and the
// FPU latency (5 cycles, what GCC charges for an Allegrex add.s or mul.s).
// The latencies are estimates: read the low/high range, not one figure, and
// confirm on a console with the hardware test.
//
// usage: sim program.elf [input-file ...]
// The program reads its inputs with syscall 1..4 (see runtime.c).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <elf.h>

static constexpr uint32_t Base=0x08800000, Size=48u<<20;
static std::vector<uint8_t> ram(Size);
[[noreturn]] static void die(const char *what,uint32_t a,uint32_t b=0){std::fprintf(stderr,"sim: %s %08x %08x\n",what,a,b);std::exit(2);}
template<class T> static T &at(uint32_t address){
    uint32_t offset=(address&0x1fffffff)-Base;
    if(offset>Size-sizeof(T)||(address&(sizeof(T)-1)))die("bad address",address);
    return *reinterpret_cast<T*>(ram.data()+offset);
}
struct Cache {
    // 16 KiB, 2 ways, 64-byte lines: 128 sets.
    uint32_t tag[128][2]={};bool dirty[128][2]={};uint8_t recent[128]={};uint64_t misses=0,writebacks=0;
    bool access(uint32_t address,bool write){
        uint32_t line=address>>6,set=line&127;
        for(int w=0;w<2;w++)if(tag[set][w]==line){recent[set]=w;dirty[set][w]|=write;return true;}
        int w=recent[set]^1;misses++;if(dirty[set][w])writebacks++;
        tag[set][w]=line;dirty[set][w]=write;recent[set]=w;return false;
    }
} icache,dcache;

static uint32_t r[32],hi,lo,pc,fcr31;static float f[32];
static uint64_t instructions,multiplies,mulStall,loadStall,branches,fpStall,fpOps;
struct Region {uint64_t instructions=0,imiss=0,dmiss=0,writebacks=0,mulStall=0,loadStall=0,branches=0,fpStall=0,fpOps=0;};
static Region mark(){return {instructions,icache.misses,dcache.misses,dcache.writebacks,mulStall,loadStall,branches,fpStall,fpOps};}
static Region operator-(Region a,const Region &b){a.instructions-=b.instructions;a.imiss-=b.imiss;a.dmiss-=b.dmiss;a.writebacks-=b.writebacks;a.mulStall-=b.mulStall;a.loadStall-=b.loadStall;a.branches-=b.branches;a.fpStall-=b.fpStall;a.fpOps-=b.fpOps;return a;}
struct Model {const char *name;int miss,writeback,mul,load,taken,fp,fpOp;};
// mulStall and loadStall count the stalled cycles for a 5-cycle multiplier and
// a one-cycle load delay; the high model scales them. fpOp is what an FPU
// operation costs beyond its issue cycle.
static const Model models[]={{"low",30,8,1,1,0,1,0},{"mid",45,15,1,1,1,1,0},{"high",70,30,2,2,2,2,1}};
static double cycles(const Region &x,const Model &m){
    return double(x.instructions)+double(x.imiss+x.dmiss)*m.miss+double(x.writebacks)*m.writeback+double(x.mulStall)*m.mul+double(x.loadStall)*m.load+double(x.branches)*m.taken+double(x.fpStall)*m.fp+double(x.fpOps)*m.fpOp;
}
struct Symbol {uint32_t address,size;std::string name;};
static std::vector<Symbol> symbols;static std::vector<Region> profile;static bool profiling=false;
static const bool wanted=std::getenv("PROFILE")!=nullptr;   // slows the run about four times
static int symbolAt(uint32_t a){
    auto it=std::upper_bound(symbols.begin(),symbols.end(),a,[](uint32_t v,const Symbol &s){return v<s.address;});
    return it==symbols.begin()?-1:int(it-symbols.begin())-1;
}
static void load(const char *path){
    FILE *file=std::fopen(path,"rb");if(!file){std::perror(path);std::exit(2);}
    std::vector<uint8_t> b;uint8_t part[65536];size_t n;while((n=std::fread(part,1,sizeof(part),file)))b.insert(b.end(),part,part+n);std::fclose(file);
    auto e=reinterpret_cast<Elf32_Ehdr*>(b.data());if(b.size()<sizeof(*e)||std::memcmp(e->e_ident,ELFMAG,4)||e->e_machine!=EM_MIPS)die("not a MIPS ELF",0);
    auto ph=reinterpret_cast<Elf32_Phdr*>(b.data()+e->e_phoff);
    for(int i=0;i<e->e_phnum;i++)if(ph[i].p_type==PT_LOAD&&ph[i].p_filesz)std::memcpy(&at<uint8_t>(ph[i].p_vaddr),b.data()+ph[i].p_offset,ph[i].p_filesz);
    auto sh=reinterpret_cast<Elf32_Shdr*>(b.data()+e->e_shoff);
    for(int i=0;i<e->e_shnum;i++)if(sh[i].sh_type==SHT_SYMTAB){
        auto names=reinterpret_cast<char*>(b.data()+sh[sh[i].sh_link].sh_offset);auto sym=reinterpret_cast<Elf32_Sym*>(b.data()+sh[i].sh_offset);
        for(size_t k=0;k<sh[i].sh_size/sizeof(*sym);k++)if(ELF32_ST_TYPE(sym[k].st_info)==STT_FUNC)symbols.push_back({sym[k].st_value,sym[k].st_size,names+sym[k].st_name});
    }
    std::sort(symbols.begin(),symbols.end(),[](auto &a,auto &b){return a.address<b.address;});
    pc=e->e_entry;r[29]=Base+Size-64;
}
static std::vector<FILE*> inputs;static Region started;static int status=-1;
static void report(const char *name,const Region &x,double seconds){
    std::printf("%s instructions=%llu imiss=%llu dmiss=%llu writebacks=%llu",name,(unsigned long long)x.instructions,(unsigned long long)x.imiss,(unsigned long long)x.dmiss,(unsigned long long)x.writebacks);
    for(auto &m:models){double c=cycles(x,m);if(seconds>0)std::printf(" %s=%.2f%%",m.name,c/seconds/333e6*100);else std::printf(" %s=%.3fMc",m.name,c/1e6);}
    std::printf("\n");
}
static void syscall(){
    switch(r[2]){
    case 1:{ // read(input, buffer, size)
        FILE *file=r[4]<inputs.size()?inputs[r[4]]:nullptr;r[2]=file?uint32_t(std::fread(&at<uint8_t>(r[5]),1,r[6],file)):0;break;}
    case 2:std::fwrite(&at<uint8_t>(r[4]),1,r[5],stdout);break;
    case 3:started=mark();profile.assign(symbols.size(),{});profiling=wanted;break;
    case 4:{ // stop(name, milliseconds of audio)
        profiling=false;auto x=mark()-started;double seconds=r[5]/1000.0;report(reinterpret_cast<char*>(&at<uint8_t>(r[4])),x,seconds);
        if(wanted){
            std::vector<std::pair<double,size_t>> rows;for(size_t i=0;i<profile.size();i++)if(profile[i].instructions)rows.push_back({cycles(profile[i],models[1]),i});
            std::sort(rows.rbegin(),rows.rend());double total=cycles(x,models[1]);
            for(size_t i=0;i<rows.size()&&i<16;i++){auto &p=profile[rows[i].second];std::printf("  %5.1f%% %-28s ins=%llu dmiss=%llu imiss=%llu mul=%llu load=%llu fp=%llu\n",rows[i].first*100/total,symbols[rows[i].second].name.c_str(),(unsigned long long)p.instructions,(unsigned long long)p.dmiss,(unsigned long long)p.imiss,(unsigned long long)p.mulStall,(unsigned long long)p.loadStall,(unsigned long long)p.fpStall);}
        }break;}
    case 6:if(const char *path=std::getenv("PCM")){FILE *file=std::fopen(path,"wb");std::fwrite(&at<uint8_t>(r[4]),1,r[5],file);std::fclose(file);}break; // dump(pcm, size)
    case 5:status=int(r[4]);break;
    default:die("syscall",r[2],pc);
    }
}
int main(int argc,char **argv){
    if(argc<2){std::fprintf(stderr,"usage: sim program.elf [input ...]\n");return 2;}
    load(argv[1]);for(int i=2;i<argc;i++){FILE *file=std::fopen(argv[i],"rb");if(!file){std::perror(argv[i]);return 2;}inputs.push_back(file);}
    uint32_t next=pc+4;uint64_t hiloReady=0,clock=0,fpReady[32]={};int loaded=0;
    while(status<0){
        if(instructions>20000000000ull)die("still running after 20 billion instructions",pc,r[31]);
        uint32_t here=pc,op=at<uint32_t>(here);pc=next;next+=4;
        Region before;int owner=-1;if(profiling){before=mark();owner=symbolAt(here);}
        icache.access(here,false);instructions++;clock++;
        uint32_t s=op>>21&31,t=op>>16&31,d=op>>11&31,a=op>>6&31;int32_t imm=int16_t(op);uint32_t target;
        uint32_t major=op>>26;
        // The delay slot of a load: one stalled cycle when its result is used.
        if(loaded){bool uses=s==uint32_t(loaded)||((major==0||major==28||major==4||major==5||major>=40)&&t==uint32_t(loaded));if(uses&&major!=2&&major!=3){loadStall++;clock++;}loaded=0;}
        auto branch=[&](bool take){if(take){next=here+4+(imm<<2);branches++;}};
        auto likely=[&](bool take){if(take){next=here+4+(imm<<2);branches++;}else{pc=next;next+=4;}};
        auto waitHilo=[&]{if(hiloReady>clock){mulStall+=hiloReady-clock;clock=hiloReady;}};
        auto waitFp=[&](uint32_t reg){if(fpReady[reg]>clock){fpStall+=fpReady[reg]-clock;clock=fpReady[reg];}};
        auto address=[&]{return r[s]+imm;};
        auto data=[&](uint32_t x,bool write){dcache.access((x&0x1fffffff),write);};
        switch(major){
        case 0:switch(op&63){
            case 0:r[d]=r[t]<<a;break;
            case 2:r[d]=s&1?(r[t]>>a|(a?r[t]<<(32-a):0)):r[t]>>a;break;
            case 3:r[d]=int32_t(r[t])>>a;break;
            case 4:r[d]=r[t]<<(r[s]&31);break;
            case 6:{uint32_t n=r[s]&31;r[d]=a&1?(r[t]>>n|(n?r[t]<<(32-n):0)):r[t]>>n;break;}
            case 7:r[d]=int32_t(r[t])>>(r[s]&31);break;
            case 8:next=r[s];branches++;break;
            case 9:{uint32_t to=r[s];r[d]=here+8;next=to;branches++;break;}
            case 10:if(!r[t])r[d]=r[s];break;
            case 11:if(r[t])r[d]=r[s];break;
            case 12:syscall();break;
            case 13:die("break",here);
            case 15:break;
            case 16:waitHilo();r[d]=hi;break;
            case 17:hi=r[s];break;
            case 18:waitHilo();r[d]=lo;break;
            case 19:lo=r[s];break;
            case 22:r[d]=r[s]?__builtin_clz(r[s]):32;break;
            case 23:r[d]=~r[s]?__builtin_clz(~r[s]):32;break;
            case 24:case 25:case 28:case 29:case 46:case 47:{
                uint32_t fn=op&63;waitHilo();multiplies++;uint64_t product=(fn&1)?uint64_t(r[s])*r[t]:uint64_t(int64_t(int32_t(r[s]))*int32_t(r[t]));
                uint64_t acc=uint64_t(hi)<<32|lo;acc=fn>=46?acc-product:fn>=28?acc+product:product;
                hi=uint32_t(acc>>32);lo=uint32_t(acc);hiloReady=clock+5;break;}
            case 26:waitHilo();if(r[t]){if(r[s]==0x80000000u&&r[t]==~0u){lo=r[s];hi=0;}else{lo=int32_t(r[s])/int32_t(r[t]);hi=int32_t(r[s])%int32_t(r[t]);}}hiloReady=clock+36;break;
            case 27:waitHilo();if(r[t]){lo=r[s]/r[t];hi=r[s]%r[t];}hiloReady=clock+36;break;
            case 32:case 33:r[d]=r[s]+r[t];break;
            case 34:case 35:r[d]=r[s]-r[t];break;
            case 36:r[d]=r[s]&r[t];break;
            case 37:r[d]=r[s]|r[t];break;
            case 38:r[d]=r[s]^r[t];break;
            case 39:r[d]=~(r[s]|r[t]);break;
            case 42:r[d]=int32_t(r[s])<int32_t(r[t]);break;
            case 43:r[d]=r[s]<r[t];break;
            case 44:r[d]=std::max(int32_t(r[s]),int32_t(r[t]));break;
            case 45:r[d]=std::min(int32_t(r[s]),int32_t(r[t]));break;
            default:die("special",op,here);
            }break;
        case 1:{int32_t v=r[s];switch(t){
            case 0:branch(v<0);break;case 1:branch(v>=0);break;case 2:likely(v<0);break;case 3:likely(v>=0);break;
            case 16:r[31]=here+8;branch(v<0);break;case 17:r[31]=here+8;branch(v>=0);break;default:die("regimm",op,here);}break;}
        case 2:next=(here&0xf0000000)|(op&0x3ffffff)<<2;branches++;break;
        case 3:r[31]=here+8;next=(here&0xf0000000)|(op&0x3ffffff)<<2;branches++;break;
        case 4:branch(r[s]==r[t]);break;
        case 5:branch(r[s]!=r[t]);break;
        case 6:branch(int32_t(r[s])<=0);break;
        case 7:branch(int32_t(r[s])>0);break;
        case 20:likely(r[s]==r[t]);break;
        case 21:likely(r[s]!=r[t]);break;
        case 22:likely(int32_t(r[s])<=0);break;
        case 23:likely(int32_t(r[s])>0);break;
        case 8:case 9:r[t]=r[s]+imm;break;
        case 10:r[t]=int32_t(r[s])<imm;break;
        case 11:r[t]=r[s]<uint32_t(imm);break;
        case 12:r[t]=r[s]&uint16_t(op);break;
        case 13:r[t]=r[s]|uint16_t(op);break;
        case 14:r[t]=r[s]^uint16_t(op);break;
        case 15:r[t]=uint32_t(op)<<16;break;
        case 17:{ // single-precision FPU
            uint32_t fmt=s,ft=t,fs=d,fd=a;auto bits=[](float v){uint32_t x;std::memcpy(&x,&v,4);return x;};auto real=[](uint32_t v){float x;std::memcpy(&x,&v,4);return x;};
            if(fmt==0){waitFp(fs);r[t]=bits(f[fs]);loaded=t;}else if(fmt==4)f[fs]=real(r[t]);else if(fmt==2)r[t]=fcr31;else if(fmt==6)fcr31=r[t];
            else if(fmt==8){bool c=fcr31>>23&1;if(t&2)likely(c==(t&1));else branch(c==(t&1));}
            else if(fmt==16){uint32_t fn=op&63;waitFp(fs);if(fn<4||fn>=48)waitFp(ft);if(fn!=6)fpOps++;fpReady[fd]=clock+(fn==3||fn==4?30:fn==6?1:5);switch(op&63){
                case 0:f[fd]=f[fs]+f[ft];break;case 1:f[fd]=f[fs]-f[ft];break;case 2:f[fd]=f[fs]*f[ft];break;case 3:f[fd]=f[fs]/f[ft];break;
                case 4:f[fd]=std::sqrt(f[fs]);break;case 5:f[fd]=std::fabs(f[fs]);break;case 6:f[fd]=f[fs];break;case 7:f[fd]=-f[fs];break;
                case 12:f[fd]=real(uint32_t(int32_t(std::nearbyint(f[fs]))));break;case 13:f[fd]=real(uint32_t(int32_t(f[fs])));break;case 36:f[fd]=real(uint32_t(int32_t((fcr31&3)==1?std::trunc(f[fs]):std::nearbyint(f[fs]))));break;
                default:if((op&48)==48){uint32_t c=op&15;bool un=std::isnan(f[fs])||std::isnan(f[ft]);bool v=(c&4&&!un&&f[fs]<f[ft])||(c&2&&!un&&f[fs]==f[ft])||(c&1&&un);fcr31=(fcr31&~(1u<<23))|uint32_t(v)<<23;}else die("fpu",op,here);}}
            else if(fmt==20){waitFp(fs);fpOps++;fpReady[fd]=clock+5;f[fd]=float(int32_t(bits(f[fs])));}else die("cop1",op,here);break;}
        case 28:die("special2",op,here);
        case 31:switch(op&63){
            case 0:{uint32_t width=d+1;r[t]=r[s]>>a&(width==32?~0u:(1u<<width)-1);break;}
            case 4:{uint32_t width=d-a+1,mask=(width==32?~0u:(1u<<width)-1)<<a;r[t]=(r[t]&~mask)|(r[s]<<a&mask);break;}
            case 32:switch(a){
                case 2:r[d]=(r[t]&0xff00ff00)>>8|(r[t]&0x00ff00ff)<<8;break;case 3:r[d]=__builtin_bswap32(r[t]);break;
                case 16:r[d]=int8_t(r[t]);break;case 24:r[d]=int16_t(r[t]);break;
                case 20:{uint32_t v=r[t],o=0;for(int i=0;i<32;i++)o|=(v>>i&1)<<(31-i);r[d]=o;break;}default:die("bshfl",op,here);}break;
            default:die("special3",op,here);}break;
        case 32:target=address();data(target,false);r[t]=int8_t(at<uint8_t>(target));loaded=t;break;
        case 33:target=address();data(target,false);r[t]=int16_t(at<uint16_t>(target));loaded=t;break;
        case 34:{target=address();data(target,false);uint32_t w=at<uint32_t>(target&~3u),n=target&3;r[t]=(r[t]&(0x00ffffffu>>(n*8)))|w<<(24-n*8);loaded=t;break;}
        case 35:target=address();data(target,false);r[t]=at<uint32_t>(target);loaded=t;break;
        case 36:target=address();data(target,false);r[t]=at<uint8_t>(target);loaded=t;break;
        case 37:target=address();data(target,false);r[t]=at<uint16_t>(target);loaded=t;break;
        case 38:{target=address();data(target,false);uint32_t w=at<uint32_t>(target&~3u),n=target&3;r[t]=n?(r[t]&(0xffffff00u<<(24-n*8)))|w>>(n*8):w;loaded=t;break;}
        case 40:target=address();data(target,true);at<uint8_t>(target)=r[t];break;
        case 41:target=address();data(target,true);at<uint16_t>(target)=r[t];break;
        case 42:{target=address();data(target,true);auto &w=at<uint32_t>(target&~3u);uint32_t n=target&3;w=(w&(n==3?0:0xffffff00u<<(n*8)))|r[t]>>(24-n*8);break;}
        case 43:target=address();data(target,true);at<uint32_t>(target)=r[t];break;
        case 46:{target=address();data(target,true);auto &w=at<uint32_t>(target&~3u);uint32_t n=target&3;w=(w&(n?(1u<<(n*8))-1:0))|r[t]<<(n*8);break;}
        case 47:break;
        case 49:target=address();data(target,false);std::memcpy(&f[t],&at<uint32_t>(target),4);fpReady[t]=clock+2;break;
        case 57:target=address();waitFp(t);data(target,true);std::memcpy(&at<uint32_t>(target),&f[t],4);break;
        default:die("opcode",op,here);
        }
        r[0]=0;
        if(profiling&&owner>=0){auto &p=profile[owner];auto x=mark()-before;p.instructions+=x.instructions;p.imiss+=x.imiss;p.dmiss+=x.dmiss;p.writebacks+=x.writebacks;p.mulStall+=x.mulStall;p.loadStall+=x.loadStall;p.branches+=x.branches;p.fpStall+=x.fpStall;p.fpOps+=x.fpOps;}
    }
    return status;
}
