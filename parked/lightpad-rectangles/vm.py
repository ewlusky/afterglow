import subprocess, json, re
LFC='/tmp/ag-lfc/lfc'; out=[]
for line in open('words.txt'):
    a, px = line.split(' |'); m=re.match(r'(.*?) (\d+) (.*)', a); name, n, words = m[1], int(m[2]), m[3].split(); px=[int(v,16) for v in px.split()]
    hx=''.join(bytes.fromhex(w)[::-1].hex() for w in words)
    o=subprocess.run([LFC,'sim','v2.bin','init','msg:%d,4,0'%0x4D4F4445,'heap:124='+hx,'heap:224=01','repaint','dump'],capture_output=True,text=True).stdout
    assert 'error' not in o, o
    got=[int(v,16) for l in o.splitlines() if re.match(r'^  ([0-9A-F]{6} ){15}$',l) for v in l.split()]
    q=lambda c:((c>>19&31)<<19)|((c>>10&63)<<10)|((c>>3&31)<<3)
    assert len(got)==225
    bad=sum(g!=q(p) for g,p in zip(got,px)); print(name,n,'rects; cells that differ from the C picture:',bad); out.append((name,px))
json.dump(out,open('px.json','w'))
