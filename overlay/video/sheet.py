import json,sys
from PIL import Image
D='../bench-out/video/'; T=[l['id'] for l in json.load(open(D+'timeline.json',encoding='utf-8')) if len(sys.argv)<2 or l['id'] in sys.argv[1:]]
for a in range(0,len(T),12):
    c=Image.new('RGB',(1920,-(-len(T[a:a+12])//3)*360))
    for i,k in enumerate(T[a:a+12]): c.paste(Image.open(D+'stills/%s.jpg'%k).resize((640,360),Image.LANCZOS),(i%3*640,i//3*360))
    c.save(D+'sheet%d.png'%(a//12))
print(len(T))
