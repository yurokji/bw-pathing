import subprocess,re
class Game:
    """drives the target the way a player would: orders in, screen out; plus raw access to its memory"""
    def __init__(s,path="./target"):
        s.p=subprocess.Popen([path],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True); s.pid=s.p.pid
        s.cmd("run 1"); s.look()   # wait until it is really up
    def cmd(s,c): s.p.stdin.write(c+"\n"); s.p.stdin.flush()
    def look(s):
        s.cmd("look"); out=[]
        while True:
            l=s.p.stdout.readline().rstrip("\n")
            if l=="--": return out
            out.append(l)
    def enemy(s): return any("D" in l for l in s.look())
    def maps(s,perm):
        r=[]
        for l in open(f"/proc/{s.pid}/maps"):
            m=re.match(r"(\w+)-(\w+) (\S+) (\w+) \S+ \S+\s*(.*)",l)
            if m[3].startswith(perm) and not m[5].startswith("[v"): r.append((int(m[1],16),int(m[2],16),int(m[4],16),m[5]))
        return r
    def read(s,a,n):
        with open(f"/proc/{s.pid}/mem","rb",0) as f: f.seek(a); return f.read(n)
    def write(s,a,b):
        with open(f"/proc/{s.pid}/mem","r+b",0) as f: f.seek(a); f.write(b)
    def base(s): return min(a for l in open(f"/proc/{s.pid}/maps") if "target" in l for a in [int(l.split("-")[0],16)])
