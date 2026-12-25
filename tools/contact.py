"""One sheet of the level captures. usage: contact.py <out.png> <second> <level>..."""
import os,sys
from PIL import Image,ImageDraw
out,t,L=sys.argv[1],sys.argv[2],sys.argv[3:]; W,H,C=384,288,5
S=Image.new('RGB',(W*C,H*((len(L)+C-1)//C)))
for i,l in enumerate(L):
    p=f'analysis/lv_{l}-{t}.png'; at=(i%C*W,i//C*H)
    if os.path.exists(p): S.paste(Image.open(p).convert('RGB').resize((W,H)),at)
    ImageDraw.Draw(S).text((at[0]+180,at[1]+4),l,fill=(255,255,0))
S.save(out)
