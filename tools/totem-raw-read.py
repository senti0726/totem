# Prints the TOTEM's live-state reports (src/totem_report.c) from its Raw HID channel. Usage: python3 tools/totem-raw-read.py [seconds]
import glob, os, sys, select, time
def find():
    out=[]
    for n in glob.glob('/sys/class/hidraw/hidraw*'):
        rd=open(n+'/device/report_descriptor','rb').read()
        name=[l for l in open(n+'/device/uevent') if l.startswith('HID_NAME=')]
        if b'\x06\x60\xff' in rd: out.append(('/dev/'+os.path.basename(n), name))
    return out
devs=find(); print(devs, flush=True)
fds=[os.open(d,os.O_RDONLY|os.O_NONBLOCK) for d,_ in devs]
end=time.time()+float(sys.argv[1] if len(sys.argv)>1 else 30)
while time.time()<end:
    r,_,_=select.select(fds,[],[],0.5)
    for fd in r:
        b=os.read(fd,64)
        if b[:1]==b'T':
            lay=int.from_bytes(b[2:6],'little'); pos=int.from_bytes(b[8:13],'little')
            print(f"layer={b[6]} mask={lay:#x} mods={b[7]:#04x} held={[i for i in range(40) if pos>>i&1]}", flush=True)
