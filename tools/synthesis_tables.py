# Prints vendor/cspot/bell/tremor/synthesis_tables.h: python3 tools/synthesis_tables.py
import math
from struct import pack,unpack
def f(x):
    x=unpack('f',pack('f',x))[0]; s='%.9g'%x
    return s+('' if '.' in s or 'e' in s else '.0')+'f'
def arr(n,v): print('static const float %s[%d] __attribute__((aligned(64)))={%s};'%(n,len(v),','.join(map(f,v))))
def cis(a): return [math.cos(a),math.sin(a)]
for L in (1024,128):
    M=L//2; J=M//8
    arr('rot%d'%L,[x for j in range(J) for m in range(8) for x in cis(math.pi*(j+J*m+.125)/L)])
    arr('tw%d'%M,[x for j in range(J) for m in range(1,8) for x in cis(2*math.pi*j*m/M)])
arr('win2048',[math.sin(math.pi/2*math.sin(math.pi*(i+.5)/2048)**2)/512 for i in range(1024)])
arr('win256',[math.sin(math.pi/2*math.sin(math.pi*(i+.5)/256)**2)/512 for i in range(128)])
arr('level',[65536*1.0649863e-07**(1-y/255) for y in range(256)])
