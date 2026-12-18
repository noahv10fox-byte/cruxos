import os
import select
import socket
import subprocess
import sys
import time

iso = sys.argv[1] if len(sys.argv) > 1 else "cruxos.iso"
sock_path = "/tmp/cruxos_qemu_monitor.sock"
if os.path.exists(sock_path):
    os.unlink(sock_path)

qemu = subprocess.Popen(
    ["qemu-system-x86_64", "-cdrom", iso, "-m", "128M",
     "-machine", "hpet=off",
     "-display", "none", "-vga", "std", "-serial", "stdio",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
     "-monitor", f"unix:{sock_path},server,nowait"],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
)

def monitor(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(1.0)
    try:
        s.connect(sock_path)
        try:
            s.recv(4096)
        except Exception:
            pass
        s.sendall((cmd + "\n").encode())
        time.sleep(0.1)
        try:
            s.recv(4096)
        except Exception:
            pass
    finally:
        s.close()

def type_line(text):
    for ch in text:
        if ch == " ":
            k = "spc"
        elif ch.isalpha():
            k = ch.lower()
        elif ch.isdigit():
            k = ch
        elif ch == "/":
            k = "slash"
        elif ch == ".":
            k = "dot"
        elif ch == "-":
            k = "minus"
        elif ch == ":":
            k = "shift-semicolon"
        elif ch == "!":
            k = "shift-1"
        else:
            k = None
        if k:
            subprocess.run(["qemu-monitor", "sendkey", k], check=False)
    subprocess.run(["qemu-monitor", "sendkey", "ret"], check=False)

def expect(text, timeout=10):
    pass

# wait for serial output
import pexpect
child = pexpect.spawn("qemu-system-x86_64", ["-cdrom", iso, "-m", "128M",
     "-machine", "hpet=off", "-display", "none", "-vga", "std", "-serial", "stdio",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0"],
     encoding="utf-8", timeout=30)
child.expect("crux> ", timeout=60)

# basic commands
child.sendline("help")
child.expect("crux> ")
child.sendline("version")
child.expect("v0.19.0")
child.expect("crux> ")
child.sendline("echo hello")
child.expect("hello")
child.expect("crux> ")
child.sendline("meminfo")
child.expect("crux> ")
child.sendline("uptime")
child.expect("crux> ")
child.sendline("pwd")
child.expect("PWD: /")
child.expect("crux> ")

# FS basic
child.sendline("write /t.txt hi")
child.expect("crux> ")
child.sendline("cat /t.txt")
child.expect("hi")
child.expect("crux> ")
child.sendline("rm /t.txt")
child.expect("crux> ")

# Stress FS
for i in range(5):
    child.sendline(f"write /stress.txt test{i}")
    child.expect("crux> ")
    child.sendline("cat /stress.txt")
    child.expect(f"test{i}")
    child.expect("crux> ")
    child.sendline("rm /stress.txt")
    child.expect("crux> ")

# VFS smoke
child.sendline("mkdir /vfs")
child.expect("crux> ")
child.sendline("cd /vfs")
child.expect("crux> ")
child.sendline("pwd")
child.expect("PWD: /vfs")
child.expect("crux> ")
child.sendline("write /vfs/a.txt hello")
child.expect("crux> ")
child.sendline("append /vfs/a.txt !")
child.expect("crux> ")
child.sendline("cat /vfs/a.txt")
child.expect("hello!")
child.expect("crux> ")
child.sendline("cp /vfs/a.txt /vfs/b.txt")
child.expect("crux> ")
child.sendline("mv /vfs/b.txt /vfs/c.txt")
child.expect("crux> ")
child.sendline("stat /vfs/c.txt")
child.expect("size=")
child.expect("crux> ")
child.sendline("cd /")
child.expect("crux> ")
child.sendline("rm /vfs/a.txt")
child.expect("crux> ")
child.sendline("rm /vfs/c.txt")
child.expect("crux> ")
child.sendline("rmdir /vfs")
child.expect("crux> ")

# Net
child.sendline("net init")
child.expect("NET:")
child.expect("crux> ")
child.sendline("arp 10.0.2.2")
i = child.expect(["ARP:", "crux> "], timeout=15)
if i == 0:
    child.expect("crux> ")
child.sendline("ping 10.0.2.2")
i = child.expect(["PING:", "crux> "], timeout=15)
if i == 0:
    child.expect("crux> ")

# DNS
child.sendline("nslookup example.com")
i = child.expect(["DNS:", "dns:", "crux> "], timeout=15)
if i in (0,1):
    child.expect("crux> ")

# HTTP
child.sendline("http get 10.0.2.2")
i = child.expect(["HTTP:", "http:", "crux> "], timeout=15)
if i in (0,1):
    child.expect("crux> ")

# Crack
child.sendline("crack 5e884898da28047151d0e56f8dc6292773603d0d6aabbdd62a11ef721d1542d8")
child.expect("crux> ")

# Shadow mode
child.sendline("shadow on")
child.expect("shadow:")
child.expect("crux> ")
child.sendline("synflood 10.0.2.2 80 10")
i = child.expect(["synflood:", "crux> "], timeout=15)
if i == 0:
    child.expect("crux> ")
child.sendline("spoof arp 10.0.2.2 10.0.2.3 5")
i = child.expect(["spoof:", "crux> "], timeout=15)
if i == 0:
    child.expect("crux> ")
child.sendline("shadow off")
child.expect("shadow:")
child.expect("crux> ")

# Reboot/exit
child.sendline("quit")
child.expect(pexpect.EOF, timeout=30)
child.close()
print("ALL TESTS PASSED")
