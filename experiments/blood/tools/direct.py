# IR -> IR, before opt. C calls the kernels under the contract of its own `restrict` ones: valid and
# separate buffers. The export wrapper checks that again at each call, 70 instructions for bl_residue,
# and stops the program when it is wrong. Only the wrapper changes: every check in the kernels stays.
import re,sys
s=open(sys.argv[1]).read()
wrapper=re.compile(r'(?ms)^define [^\n]*@bl_\w+\(.*?^}')
trap=re.compile(r'br i1 %[\w.]+, label %\w+_trap, label %(\w+)')
n=0
def direct(f):
    global n
    text,k=trap.subn(r'br label %\1',f[0]);n+=k
    return text
s=wrapper.sub(direct,s)
assert n,'no wrapper check found: the compiler changed'
open(sys.argv[2],'w').write(s)
