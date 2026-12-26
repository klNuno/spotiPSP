# IR -> IR: orders each block for a single-issue core whose FPU answers after 5 cycles. LLVM has no
# Allegrex model. The first instruction in source order that would not wait goes next, among WINDOW.
import re,sys
WINDOW=int(sys.argv[3]) if len(sys.argv)>3 else 24
NAME=re.compile(r'%[\w.$]+')
def cost(t):
    if re.match(r'(getelementptr|bitcast)\b',t):return 0,0
    if re.match(r'(fadd|fsub|fmul|fneg)\b',t) or 'cvt.s.w' in t:return 1,5
    if t.startswith('load'):return 1,2
    if t.startswith('mul'):return 1,6
    return 1,1
def scopes(l,kind):
    m=re.search(r'!%s !(\d+)'%kind,l)
    return sets.get(m[1],set()) if m else set()
def place(l):
    # Base and constant byte offset of an access, through the getelementptr that made its address.
    p=re.search(r'ptr (%[\w.$]+)',l)
    return where.get(p[1],(p[1],0)) if p else None
def apart(load,store):
    p,q=place(load),place(store)
    if p and q and p[0]==q[0] and abs(p[1]-q[1])>=4:return True
    # What the compiler already proved: the scope of one access is in the other's noalias list.
    a,b=scopes(load,'alias\\.scope'),scopes(store,'alias\\.scope')
    return bool(a and a<=scopes(store,'noalias') or b and b<=scopes(load,'noalias'))
def order(lines,constant):
    nodes=[];made={};stores=[];loads=[];barrier=None
    for i,l in enumerate(lines):
        m=re.match(r'\s*(?:(%[\w.$]+) = )?(?:tail |nofpclass\([^)]*\) )*(.*)',l);t=m[2]
        deps={made[n] for n in NAME.findall(t) if n in made}
        if barrier is not None:deps.add(barrier)
        if t.startswith('load'):
            p=re.search(r'ptr (%[\w.$]+|@[\w.$]+)',t)
            if not (p and (p[1] in constant or p[1].startswith('@qconst'))):
                deps.update(k for k in stores if not apart(l,lines[k]))
                loads.append(i)
        elif t.startswith('store'):
            deps.update(stores[-1:]);deps.update(k for k in loads if not apart(lines[k],l));stores.append(i)
        elif 'call' in t.split('(')[0] and ' asm ' not in t and '@llvm.fmuladd' not in t:
            deps=set(range(i));barrier=i
        if m[1]:made[m[1]]=i
        nodes.append((deps,)+cost(t))
    ready={};done=[];left=list(range(len(lines)));clock=0
    while left:
        best=None
        for i in left[:WINDOW]:
            if any(d not in ready for d in nodes[i][0]):continue
            when=max([ready[d] for d in nodes[i][0]],default=0)
            if best is None or max(when,clock)<best[0]:best=(max(when,clock),i)
            if best[0]<=clock:break
        clock,i=best;left.remove(i);done.append(lines[i])
        ready[i]=clock+nodes[i][2];clock+=nodes[i][1]
    return done
text=open(sys.argv[1]).read()
sets={m[1]:set(re.findall(r'!\d+',m[2])) for m in re.finditer(r'(?m)^!(\d+) = !\{(![\d][^}]*)\}',text)}
out=[];body=[];constant=set();inside=False;where={}
def flush():
    global body
    out.extend(order(body,constant) if len(body)>12 else body);body=[]
for l in text.split('\n'):
    if l.startswith('define'):
        inside=True;constant=set();where={}
    m=re.match(r'\s+(%[\w.$]+) = getelementptr (?:inbounds )?(i8|i32|float), ptr (%[\w.$]+), i32 (-?\d+)\b',l)
    if m:
        base,offset=where.get(m[3],(m[3],0));where[m[1]]=(base,offset+int(m[4])*(1 if m[2]=='i8' else 4))
    m=re.match(r'\s+(%[\w.$]+) = (getelementptr [^\n]*?ptr|call ptr asm "", "=r,0"\(ptr) (%[\w.$]+|@qconst\w+)',l)
    if m and (m[3] in constant or m[3].startswith('@qconst')):constant.add(m[1])
    fixed=not inside or not l.startswith('  ') or re.match(r'\s+(%[\w.$]+ = phi|br |ret |switch |unreachable|\]|i\d+ |call ptr asm|;)',l) or l.strip()==''
    if fixed:flush();out.append(l)
    else:body.append(l)
    if l=='}':inside=False
flush()
open(sys.argv[2],'w').write('\n'.join(out))
