# IR -> IR: what the Allegrex has and LLVM's MIPS target does not know, as inline assembly.
import re,sys
s=open(sys.argv[1]).read()
# psp-gcc passes the first eight words in $4 to $11; so does LLVM's fastcc, not its C convention.
s=re.sub(r'(?m)^(define .*?)ccc? ?(.*@bl_)',r'\1fastcc \2',s) if 'ccc ' in s else re.sub(r'(?m)^define (.*@bl_)',r'define fastcc \1',s)
CALL=r'(?:tail )?call (?:noundef )?(?:range\([^)]*\) )?i32 @llvm\.%s\.i32\(i32 ([^,]+), i32 ([^)]+)\)'
asm='call i32 asm "%s $0,$1,$2", "=r,r,r"(i32 %s, i32 %s)'
out=[]
for f in re.split(r'(?m)^(?=define )',s):
    # A maximum with a positive constant is positive: the unsigned minimum LLVM made of it is a signed one.
    positive=set(re.findall(r'(%[\w.]+) = '+CALL.replace('([^,]+)','[^,]+').replace('([^)]+)',r'[1-9]\d*')%'smax',f))
    f=re.sub(CALL%'umin',lambda m:asm%('min',m[1],m[2]) if m[1] in positive and m[2].isdigit() else m[0],f)
    f=re.sub(CALL%'smin',lambda m:asm%('min',m[1],m[2]),f)
    f=re.sub(CALL%'smax',lambda m:asm%('max',m[1],m[2]),f)
    # Integer to float straight from an FPU register, so that the load goes there too.
    f=re.sub(r'(?m)^(\s*)(%[\w.]+) = sitofp i32 (%[\w.]+) to float',r'\1\2.w = bitcast i32 \3 to float\n\1\2 = call float asm "cvt.s.w $0,$1", "=f,f"(float \2.w)',f)
    # One register per table for the whole function: left alone, the address is built again at each use.
    names=[]
    def table(m):
        if m[2] not in names:names.append(m[2])
        return '%sptr %%table%d,'%(m[1],names.index(m[2]))
    f=re.sub(r'(= getelementptr [^\n(]*?)ptr @(qconst_val_\w+),',table,f)
    if names:
        head=''.join('  %%table%d = call ptr asm "", "=r,0"(ptr @%s)\n'%(i,n) for i,n in enumerate(names))
        f=re.sub(r'(?m)^(define [^\n]*\{\n(?:[\w.]+:[^\n]*\n)?)',lambda m:m[1]+head,f,count=1)
    out.append(f)
s=re.sub(r' "frame-pointer"="[a-z-]*"','',''.join(out))
open(sys.argv[2],'w').write(s)
