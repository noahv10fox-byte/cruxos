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
        else:
            continue
        if ch.isupper():
            monitor("sendkey shift-" + k)
        else:
            monitor("sendkey " + k)
        time.sleep(0.03)
    monitor("sendkey ret")
    time.sleep(0.3)

# wait for boot + desktop
time.sleep(8)

# interactive commands
type_line("about")
time.sleep(1)
type_line("mem")
time.sleep(1)
type_line("ticks")
time.sleep(2)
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
time.sleep(3)
type_line("udp 10.0.2.2 7 hola")
time.sleep(3)
type_line("user")
time.sleep(2)
type_line("spawn beta")
time.sleep(2)
type_line("events")
time.sleep(3)
type_line("trace 1")
time.sleep(2)
type_line("log save /tmp/log.txt")
time.sleep(2)
type_line("cat /tmp/log.txt")
time.sleep(2)

# Phase 11 tests
type_line("shadow on")
time.sleep(1)
type_line("sniff on")
time.sleep(1)
type_line("ping 10.0.2.2")
time.sleep(3)
type_line("sniff dump")
time.sleep(2)
type_line("sniff off")
time.sleep(1)
type_line("scan arp")
time.sleep(8)
type_line("scan ports 10.0.2.2 1-8")
time.sleep(10)
type_line("scan ports 10.0.2.2 20-40")
time.sleep(10)
type_line("tcp 10.0.2.2 80 hello")
time.sleep(4)
type_line("sniff filter tcp")
time.sleep(1)
type_line("sniff dump")
time.sleep(1)
type_line("sniff filter clear")
time.sleep(1)
type_line("sombra status")
time.sleep(1)
type_line("sniff save /tmp/cap.txt")
time.sleep(1)
type_line("cat /tmp/cap.txt")
time.sleep(1)
type_line("http get 10.0.2.2 80 /")
time.sleep(3)
type_line("arp table")
time.sleep(1)
type_line("recon 10.0.2.2")
time.sleep(8)
type_line("sniff filter ip 10.0.2.2")
time.sleep(1)
type_line("sniff dump")
time.sleep(1)
type_line("sniff filter clear")
time.sleep(1)
type_line("sha256 abc")
time.sleep(1)
type_line("crc32 abc")
time.sleep(1)
type_line("write /tmp/secret.txt hello")
time.sleep(1)
type_line("crypt enc /tmp/secret.txt key")
time.sleep(1)
type_line("crypt dec /tmp/secret.txt key")
time.sleep(1)
type_line("cat /tmp/secret.txt")
time.sleep(1)
type_line("spoof arp 10.0.2.2 10.0.2.3 3")
time.sleep(2)
type_line("synflood 10.0.2.2 80 10")
time.sleep(2)
type_line("shadow off")
time.sleep(1)

# screendump desktop (dark theme)
monitor("screendump /tmp/cruxos-screen.ppm")
time.sleep(1)
# switch to light theme and capture
type_line("theme light")
time.sleep(1)
monitor("screendump /tmp/cruxos-light.ppm")
time.sleep(1)
type_line("theme dark")
time.sleep(1)
# mouse move test
monitor("mouse_move 80 40")
time.sleep(0.5)
monitor("screendump /tmp/cruxos-mouse.ppm")
time.sleep(1)
# drag attempt: move to a title bar and drag
monitor("mouse_move 120 90")
time.sleep(0.2)
monitor("mouse_button 1")
time.sleep(0.2)
monitor("mouse_move 40 40")
time.sleep(0.2)
monitor("mouse_button 0")
time.sleep(0.5)
monitor("screendump /tmp/cruxos-drag.ppm")
time.sleep(1)

type_line("halt")

out = b""
start = time.time()
while time.time() - start < 150:
    if qemu.poll() is not None:
        try:
            rest = qemu.stdout.read()
            if rest:
                out += rest
        except Exception:
            pass
        break
    r, _, _ = select.select([qemu.stdout], [], [], 0.2)
    if r:
        chunk = os.read(qemu.stdout.fileno(), 4096)
        if chunk:
            out += chunk
            if b"Halting" in out:
                time.sleep(0.5)
                while True:
                    r2, _, _ = select.select([qemu.stdout], [], [], 0.1)
                    if not r2:
                        break
                    more = os.read(qemu.stdout.fileno(), 4096)
                    if not more:
                        break
                    out += more
                break
        else:
            time.sleep(0.1)

qemu.terminate()
try:
    qemu.wait(timeout=5)
except Exception:
    qemu.kill()

text = out.decode(errors="ignore")

checks = [
    ("CruxOS v0.18.0", "about version"),
    ("PMM: total=", "mem command"),
    ("ticks=", "ticks command"),
    ("theme: light", "theme light"),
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
    ("events:", "events command"),
    ("TASK_CREATE", "task create event"),
    ("SYSCALL", "syscall event"),
    ("NET_PING", "ping event"),
    ("NET_UDP", "udp event"),
    ("trace: pid=1", "trace command"),
    ("log save: /tmp/log.txt ok", "log save"),
    ("sniff: on", "sniff on"),
    ("sniff: off", "sniff off"),
    ("scan arp:", "scan arp cmd"),
    ("scan ports:", "scan ports cmd"),
    ("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 vector"),
    ("crc32:", "crc32 cmd"),
    ("crypt: ok", "crypt ok"),
    ("tcp:", "tcp command"),
    ("sniff: filter", "sniff filter cmd"),
    ("shadow: on", "shadow on"),
    ("shadow: off", "shadow off"),
    ("sombra: ", "sombra status"),
    ("sniff save:", "sniff save cmd"),
    ("http:", "http get cmd"),
    ("arp table:", "arp table cmd"),
    ("recon:", "recon cmd"),
    ("sniff: filter ip", "sniff filter ip cmd"),
    ("spoof: done", "spoof arp cmd"),
    ("synflood: sent", "synflood cmd"),
    ("scan ports:", "scan ports cmd"),
    ("hello", "crypt round trip"),
    ("type=CMD", "saved log content"),
]

failed = []
for needle, name in checks:
    if needle not in text:
        failed.append(name)

# Pixel checks on screendump
def read_ppm(path):
    try:
        with open(path, "rb") as f:
            data = f.read()
    except Exception:
        return None
    # parse header
    idx = 0
    def skip_ws():
        nonlocal idx
        while idx < len(data) and data[idx:idx+1] in (b" ", b"\t", b"\n", b"\r"):
            idx += 1
    # magic
    if not data.startswith(b"P6"):
        # maybe P3? no
        pass
    idx = 2
    skip_ws()
    # width
    def read_num():
        nonlocal idx
        skip_ws()
        start = idx
        while idx < len(data) and data[idx:idx+1].isdigit():
            idx += 1
        return int(data[start:idx])
    w = read_num()
    h = read_num()
    maxv = read_num()
    # single whitespace
    idx += 1
    pixels = data[idx:]
    return w, h, pixels

# tick advance check (two samples)
import re as _re
_tick_vals = [int(m.group(1)) for m in _re.finditer(r"ticks=(\d+)", text)]
if len(_tick_vals) < 2:
    failed.append("ticks samples missing")
else:
    if not (_tick_vals[-1] > _tick_vals[0]):
        failed.append("ticks did not advance")

screen = read_ppm("/tmp/cruxos-screen.ppm")
if screen is None:
    failed.append("screendump missing")
else:
    w, h, px = screen
    if w < 640 or h < 480:
        failed.append("screendump small")
    # count distinctive colors
    red = yellow = green = blue = 0
    n = len(px) // 3
    for i in range(n):
        r = px[i*3]; g = px[i*3+1]; b = px[i*3+2]
        if r > 200 and g < 90 and b < 90:
            red += 1
        if r > 200 and g > 180 and b < 90:
            yellow += 1
        if g > 150 and r < 90 and b < 90:
            green += 1
        if b > 150 and r < 120 and g < 120:
            blue += 1
    if red < 5:
        failed.append("no red button")
    if yellow < 5:
        failed.append("no yellow button")
    if green < 5:
        failed.append("no green button")
    if blue < 100:
        failed.append("no blue ui")

# light theme screendump: should have many bright pixels (light background)
light = read_ppm("/tmp/cruxos-light.ppm")
if light is None:
    failed.append("light screendump missing")
else:
    w,h,px = light
    bright = 0
    n = len(px)//3
    for i in range(n):
        r = px[i*3]; g = px[i*3+1]; b = px[i*3+2]
        if r > 200 and g > 200 and b > 200:
            bright += 1
    if bright < 5000:
        failed.append("light theme not bright")

if failed:
    print("FAILED checks:", failed)
    print("OUTPUT LEN:", len(text))
    print("----- OUTPUT TAIL -----")
    print(text[-8000:])
    raise SystemExit(1)

print("All checks passed.")
