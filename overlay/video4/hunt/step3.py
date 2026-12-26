import sys,re; sys.path.insert(0,sys.argv[1])
from proc import Game
OFF=0xb52c
def code(g): return next((a,b,o) for a,b,o,n in g.maps("r-x") if "target" in n)
def changed(g,path):                                   # shield: is the game's code still the code in its own file?
    a,b,o=code(g); disk=open(path,"rb").read()[o:o+b-a]; mem=g.read(a,len(disk))
    return [(hex(a+i-g.base()),f"{disk[i]:02x}->{mem[i]:02x}") for i in range(len(disk)) if disk[i]!=mem[i]]
SIG=re.compile(rb"\xf6\x40.\x20\x75.\x44\x89.\x23\x50.\x74.",re.S)   # test hidden flag / jne / mov mask / and / je
def by_sig(g):
    a,b,o=code(g); m=[x for x in SIG.finditer(g.read(a,b-a))]; return [a+x.end()-2 for x in m]
g=Game("./target"); g.cmd("go 4 12"); g.cmd("run 600")
print("v1 before:",g.enemy(),"| bytes at the jump:",g.read(g.base()+OFF,2).hex())
g.write(g.base()+OFF,b"\x90\x90"); print("v1 jump erased: enemy on screen =",g.enemy()); print("\n".join(l for l in g.look() if "D" in l or "M" in l)); print("shield, code vs file:",changed(g,"./target")); g.p.kill()
for path in ("./target","./target","./target_v2"):
    g=Game(path); g.cmd("go 4 12"); g.cmd("run 600"); b=g.base()
    print(f"\n{path} restarted at {b:#x}: fixed offset {OFF:#x} holds {g.read(b+OFF,2).hex()}",end=""); s=by_sig(g)
    print(" | pattern finds",[hex(x-b) for x in s],[g.read(x,2).hex() for x in s])
    if len(s)==1: g.write(s[0],b"\x90\x90"); print("   patched there: enemy on screen =",g.enemy())
    g.p.kill()
g=Game("./target"); g.cmd("go 4 12"); g.cmd("run 600")   # spear 4: change nothing, only read
from step2 import find
a=find(g); xy=g.read(a+0x20,8); x,y=int.from_bytes(xy[:4],"little"),int.from_bytes(xy[4:],"little")
print(f"\nread only: position fields next to the switch say tile ({x//32},{y//32}); on screen = {g.enemy()}; shield sees {changed(g,'./target')}"); g.p.kill()
