# change the light's colour while the driver runs; what does white come to?
import os,re,select,socket,json,subprocess,sys,time
R="/mnt/scratch/geoduck-tmp/"; Q="/tmp/qmp.sock"
if os.path.exists(Q): os.remove(Q)
a=[R+"qemu-bench-new/qemu-src/build/qemu-system-arm","-M","gm8126,sensor=ov9710","-global","gm-sys8126.chip-id=0x81262200","-display","none","-serial","stdio","-monitor","none","-nic","none","-qmp","unix:"+Q+",server=on,wait=off","-kernel",R+"review928/build/arch/arm/boot/zImage","-dtb",R+"review928/build/arch/arm/boot/dts/grainmedia/gm8126-tv-ip862ic.dtb","-initrd",R+"review928/init.cpio","-append","console=ttyS0,115200 rdinit=/bin/sh"]
p=subprocess.Popen(a,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT); d=b""
def rd(t):
    global d
    e=time.monotonic()+t
    while time.monotonic()<e:
        if select.select([p.stdout],[],[],.1)[0]: d+=os.read(p.stdout.fileno(),65536)
def wait(x,t=120):
    e=time.monotonic()+t
    while not re.search(x,d) and time.monotonic()<e: rd(.3)
wait(rb"[~/] # *$")
q=socket.socket(socket.AF_UNIX); q.connect(Q); f=q.makefile("rw")
def qmp(c,**k):
    f.write(json.dumps({"execute":c,"arguments":k} if k else {"execute":c})+"\n"); f.flush()
    while True:
        r=json.loads(f.readline())
        if "return" in r or "error" in r: return r
f.readline(); qmp("qmp_capabilities")
def light(r,b):
    for n,v in(("light-r",r),("light-b",b)):
        x=qmp("qom-set",path="/machine/scene",property=n,value=v)
        if "error" in x: print(x)
def cmd(c): p.stdin.write((c+"\n").encode()); p.stdin.flush()
light(862,511)
cmd("mount -t proc proc /proc; mount -t sysfs sysfs /sys; mount -t devtmpfs devtmpfs /dev; /capture-test /dev/video0 1280 720 3000 1 -1 - 0 | grep -v FRAME &"); rd(5)
def show(n,t=9,step=.5):
    global d
    out=[]; e=time.monotonic()
    while time.monotonic()-e<t:
        d=b""; cmd("/ctl /dev/video0 get"); wait(rb"blue=\d+",5); m=re.search(rb"red=(\d+) blue=(\d+)",d)
        if m: out.append((int(m[1]),int(m[2])))
        rd(step)
    i=next((k for k,v in enumerate(out) if v==out[-1]),0)
    print("%-44s %s ... settled %s after %.1f s"%(n,out[:7],out[-1],i*step*1.1))
show("start, stock's daylight (862,511)",4)
light(1093,458); show("incandescent (1093,458), wants 937 2236")
light(731,568); show("white LED (731,568), wants 1401 1803")
light(740,486); show("the flashlight (740,486), wants 1384 2107")
light(500,350); show("green light, not white: hold",4)
light(1000,900); show("purple: hold",4)
cmd("/ctl /dev/video0 awb=0 red=3000 blue=700"); rd(1); show("by hand",1.5)
cmd("/ctl /dev/video0 awb=1"); rd(1); show("automatic again, still purple: daylight",3)
light(1093,458); show("incandescent",6)
for k in range(6):
    cmd("/ctl /dev/video0 awb=0 red=%d blue=%d"%((2400,1000) if k&1 else (800,3000))); rd(.7+k*.09); d=b""
    cmd("/ctl /dev/video0 awb=1 sleep500 get"); wait(rb"red=\d+ blue=\d+",8); m=re.search(rb"red=(\d+) blue=(\d+)",d); print("first step from hand-set gains: %s %s (wants 937 2236)"%(m[1].decode(),m[2].decode()))
light(580,760); show("light of a screen (580,760), wants 1766 1347",11)
light(1093,458); show("incandescent",11)
light(1150,440); show("a little warmer, 5%",6); light(1165,437); show("1% more: hold",3)
s=d.decode(errors="replace"); print("BAD:",[l for l in s.splitlines() if re.search("Oops|BUG|WARNING|cut here",l)]); p.kill()
