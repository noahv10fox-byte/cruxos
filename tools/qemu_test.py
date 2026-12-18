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
type_line("scan ports 10.0.2.2 1-32")
time.sleep(15)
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
while time.time() - start < 90:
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
    ("CruxOS v0.15.0", "about version")