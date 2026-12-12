import serial,time,sys
s=serial.Serial("COM3",115200,timeout=0.2)
s.dtr=True; s.rts=True; time.sleep(0.2); s.dtr=False; s.rts=False
t0=time.time(); buf=b""
def pump(dur):
    global buf
    end=time.time()+dur
    while time.time()<end:
        d=s.read(4096)
        if d:
            buf+=d
            for ln in d.decode("utf-8","replace").splitlines():
                if any(k in ln for k in ("[wn]","[talk]","[aud]","[xz]","[hb]","[boot]")):
                    print("%5.1f %s"%(time.time()-t0,ln))
pump(6)
print("--- send t")
s.write(b"t"); pump(7)
print("--- send x")
s.write(b"x"); pump(12)
s.close()
