# gdata.h S_ constants -> assembler include
import re
out=[]
for l in open('gdata.h'):
    m=re.match(r'#define ((?:S|N)_\w+) (\d+)',l)
    if m: out.append('%s equ %s'%m.groups())
open('gdata.inc','w').write('\n'.join(out)+'\n')
