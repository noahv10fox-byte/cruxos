import os
import select
import socket
import subprocess
import sys
import threading
import time

iso = sys.argv[1] if len(sys.argv) > 1 else "cruxos.iso"
sock_path = "/tmp/cruxos_qemu_monitor.sock"
if os.path.exists(sock_path):
    os.unlink(sock_path)

chunks = []
def _drain(stream):
    while True:
        b = stream.read(4096)
        if not b:
            break
        chunks.append(b)

qemu = subprocess.Popen(
    ["qemu-system-x86_64", "-cdrom", iso, "-m", "128M",
     "-machine", "hpet=off",
     "-display", "none", "-vga", "std", "-serial", "stdio",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
     "-monitor", f"unix:{sock_path},server,nowait"],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
)

threading.Thread(target=_drain, args=(qemu.stdout,), daemon=True).start()

def monitor(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(1.0)
    try:
        s.connect(sock_path)
        try: s.recv(4096)
        except Exception: pass
        s.sendall((cmd + "\n").encode())
        time.sleep(0.1)
        try: s.recv(4096)
        except Exception: pass
    finally:
        s.close()

def type_line(text):
    for ch in text:
        k = None
        if ch == " ": k = "spc"
        elif ch.isalpha(): k = ch.lower()
        elif ch.isdigit(): k = ch
        elif ch == "/": k = "slash"
        elif ch == ".": k = "dot"
        elif ch == "-": k = "minus"
        elif ch == ":": k = "shift-semicolon"
        elif ch == "_": k = "shift-minus"
        elif ch == ">": k = "shift-dot"
        elif ch == "<": k = "shift-comma"
        if k:
            if ch.isupper(): monitor("sendkey shift-" + k)
            else: monitor("sendkey " + k)
            time.sleep(0.03)
    monitor("sendkey ret")
    time.sleep(0.3)

time.sleep(8)
# basic
for c in ["about","mem","ticks","ticks","spawn alpha","tasks","screen","net","arp","events","log","help","aes","crux list","fw list","disk","perf","bench"]:
    type_line(c); time.sleep(0.8)
# fs
for c in ["ls","write /hello.txt hello","cat /hello.txt","mkdir /tmp","ls","tree","cd /tmp","pwd","write /tmp/a.txt hi","append /tmp/a.txt !","cat /tmp/a.txt","cp /tmp/a.txt /tmp/b.txt","mv /tmp/b.txt /tmp/c.txt","stat /tmp/c.txt","cd /","rm /tmp/a.txt","rm /tmp/c.txt","rmdir /tmp","rm /hello.txt"]:
    type_line(c); time.sleep(0.5)
# net
for c in ["net init","arp 10.0.2.2","ping 10.0.2.2"]:
    type_line(c); time.sleep(2)
# phase15/17
for c in ["nslookup example.com","sniff on","sniff stats","sniff clear","sniff off","shadow on","synflood 10.0.2.2 80 5","spoof arp 10.0.2.2 10.0.2.3 2","shadow off","traceroute 10.0.2.2","ports 10.0.2.2","mem","fps","banner 10.0.2.2 80","banner show","sniff on","ping 10.0.2.2","sniff save /sniff.txt","sniff clear","cat /sniff.txt"]:
    type_line(c); time.sleep(2)
# crack
type_line("crack 5e884898da28047151d0e56f8dc6292773603d0d6aabbdd62a11ef721d1542d8")
time.sleep(2)
# linux compat
type_line("linux /linux/hello")
time.sleep(2)

# F1 / Alt+Tab exercise (must not hang)
for _ in range(3):
    monitor("sendkey f1"); time.sleep(0.3)
monitor("sendkey alt-tab"); time.sleep(0.3)
type_line("halt")
time.sleep(3)

# collect output
time.sleep(0.5)
qemu.terminate()
try: qemu.wait(timeout=5)
except Exception: qemu.kill()
out = b"".join(chunks)
text = out.decode("utf-8", errors="ignore")
# basic checks
needed = ["CruxOS v0.34.0", "crux>", "help", "mem", "ticks", "traceroute", "ports", "fps", "perf:", "frame:", "heap used/total:", "LINUX_HELLO_OK", "crux packages:", "aes: self-test OK", "disk:"]
for n in needed:
    if n.lower() not in text.lower():
        print("MISSING:", n)
        for line in text.splitlines():
            if "linux" in line.lower() or "elf" in line.lower():
                print("DBG:", line)
        print(text[-500:])
        sys.exit(1)
print("ALL TESTS PASSED")
