import os
import socket
import subprocess
import time

qemu = subprocess.Popen(
    ["qemu-system-x86_64", "-cdrom", "cruxos.iso", "-m", "128M", "-nographic",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0", "-monitor", "none"],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
)

sock_path = "/tmp/cruxos_qemu_monitor.sock"
if os.path.exists(sock_path):
    os.unlink(sock_path)
subprocess.run(["pkill", "-f", "qemu-system-x86_64"], check=False)
qemu.terminate()
try:
    qemu.wait(timeout=2)
except Exception:
    qemu.kill()

qemu = subprocess.Popen(
    ["qemu-system-x86_64", "-cdrom", "cruxos.iso", "-m", "128M", "-nographic",
     "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
     "-monitor", f"unix:{sock_path},server,nowait"],
    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
)

def monitor(cmd):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock_path)
    try:
        s.recv(4096)
        s.sendall((cmd + "\n").encode())
        time.sleep(0.05)
        s.recv(4096)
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
        else:
            continue
        if ch.isupper():
            monitor("sendkey shift-" + k)
        else:
            monitor("sendkey " + k)
        time.sleep(0.05)
    monitor("sendkey ret")
    time.sleep(0.2)

# wait for boot
time.sleep(6)

# interactive commands
type_line("about")
time.sleep(1)
type_line("mem")
time.sleep(1)
type_line("ticks")
time.sleep(1)
type_line("spawn alpha")
time.sleep(1)
type_line("tasks")
time.sleep(1)
type_line("screen")
time.sleep(1)
type_line("vm")
time.sleep(1)
type_line("vtest")
time.sleep(1)
type_line("ls")
time.sleep(1)
type_line("cat hello.txt")
time.sleep(1)
type_line("cat etc/motd")
time.sleep(1)
type_line("write tmp.txt hello")
time.sleep(1)
type_line("cat tmp.txt")
time.sleep(1)
type_line("tree")
time.sleep(1)
type_line("cat noexist")
time.sleep(1)
type_line("net")
time.sleep(1)
type_line("arp")
time.sleep(1)
type_line("ping 10.0.2.2")
time.sleep(2)
type_line("udp 10.0.2.2 7 hola")
time.sleep(2)
type_line("user")
time.sleep(2)
type_line("halt")

out = b""
start = time.time()
while time.time() - start < 30:
    if qemu.stdout:
        chunk = qemu.stdout.read1(4096)
        if chunk:
            out += chunk
            if b"Halting" in out:
                time.sleep(0.5)
                break
        else:
            time.sleep(0.1)
    else:
        time.sleep(0.1)

qemu.terminate()
try:
    qemu.wait(timeout=5)
except Exception:
    qemu.kill()

text = out.decode(errors="ignore")

checks = [
    ("CruxOS v0.10.0", "about version"),
    ("PMM: total=", "mem command"),
    ("ticks=", "ticks command"),
    ("spawned alpha", "spawn command"),
    ("state", "tasks command"),
    ("framebuffer=ok", "screen command"),
    ("VM: CR3=0x", "vm command"),
    ("vtest: map/write/read OK", "vtest map"),
    ("vtest: read-only #PF handled OK", "vtest pf"),
    ("hello.txt", "ls listing"),
    ("Welcome to CruxOS", "motd?"),
    ("ok", "write ok"),
    ("hello", "cat tmp"),
    ("etc", "tree listing"),
    ("not found", "cat missing"),
    ("Hello from ring 3", "user program"),
    ("52:54:00", "net mac"),
    ("arp:", "arp command"),
    ("ping: reply", "ping reply"),
    ("udp:", "udp command"),
]

failed = []
for needle, name in checks:
    if needle not in text:
        failed.append(name)

if failed:
    print("FAILED checks:", failed)
    print("----- OUTPUT -----")
    print(text[-4000:])
    raise SystemExit(1)

print("All checks passed.")
