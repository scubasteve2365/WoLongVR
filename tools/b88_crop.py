import numpy as np
from PIL import Image, ImageDraw
for tag in ('up_w3','bal_w3'):
  s=np.load(f'p_{tag}_f3_still_box.npy'); h,w=s.shape[1:3]
  rows=[]
  for (y0,x0,nm) in ((int(h*.40),int(w*.40),'grass'),(int(h*.80),int(w*.15),'ground'),(int(h*.12),int(w*.20),'character')):
    pan=[]
    for i,lab in enumerate(('drawn (real eye)','rebuilt Soft','rebuilt Sharp')):
      c=Image.fromarray(s[i,y0:y0+300,x0:x0+400]).resize((800,600),Image.NEAREST); d=ImageDraw.Draw(c)
      d.rectangle([0,0,330,34],fill=(0,0,0)); d.text((8,10),f'{nm}: {lab}',fill=(255,255,0)); pan.append(np.asarray(c))
    rows.append(np.concatenate(pan,1))
  Image.fromarray(np.concatenate(rows,0)).save(f'crops_{tag}.jpg',quality=90)
  print(tag, Image.open(f'crops_{tag}.jpg').size)
