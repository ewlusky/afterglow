import sys,subprocess
from PIL import Image
names=sys.argv[2:]; ims=[Image.open(f'svg/{n}.png') for n in names]
W=sum(i.width for i in ims)+12*(len(ims)-1); H=max(i.height for i in ims)
o=Image.new('RGB',(W,H),(90,90,100)); x=0
for i in ims: o.paste(i,(x,0)); x+=i.width+12
o.save(sys.argv[1])
