import json, os, socket, subprocess, sys, time

iso = sys.argv[1] if len(sys.argv) > 1 else "cruxos.iso"
qmp_path = "/tmp/cruxos-qmp.sock"
serial_path = "/tmp/cruxos-serial.log"
for p in (qmp_path, serial_path):
    try:
        os.remove(p)
    except FileNotFoundError:
        pass

proc = subprocess.Popen(
    ["qemu-system-x86_64", "-M", "q35", "-cdrom", iso, "-m", "256M",
     "-display", "none", "-serial", "file:" + serial_path,
     "-qmp", "unix:" + qmp_path + ",server,nowait", "-no-reboot"],
    stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

for _ in range(100):
    if os.path.exists(qmp_path):
        break
    time.sleep(0.1)
else:
    proc.kill()
    print("FAIL: qmp socket not created")
    sys.exit(1)

s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(5)
s.connect(qmp_path)
s.recv(4096)
s.sendall(b'{"execute":"qmp_capabilities"}\n')
s.recv(4096)

def monitor(cmd):
    payload = {"execute": "human-monitor-command", "arguments": {"command-line": cmd}}
    s.sendall((json.dumps(payload) + "\n").encode())
    time.sleep(0.1)
    try:
        s.recv(4096)
    except socket.timeout:
        pass

def type_line(text):
    for ch in text:
        if ch == " ":
            k = "spc"
        elif ch.isalpha():
            k = ch.lower()
        else:
            continue
        if ch.isupper():
            monitor("sendkey shift-" + k)
        else:
            monitor("sendkey " + k)
        time.sleep(0.05)
    monitor("sendkey ret")
    time.sleep(0.5)

time.sleep(3)
type_line("help")
time.sleep(1)
type_line("about")
time.sleep(1)
type_line("echo hello")
time.sleep(1)

proc.terminate()
try:
    proc.wait(timeout=5)
except subprocess.TimeoutExpired:
    proc.kill()

with open(serial_path) as f:
    out = f.read()

print("=== SERIAL OUTPUT ===")
print(out)
print("=== END ===")

checks = [("crux>", "prompt"), ("Commands:", "help header"), ("CruxOS v0.2.0", "about version"), ("hello", "echo output")]
ok = True
for needle, label in checks:
    if needle not in out:
        print("FAIL: missing", label, repr(needle))
        ok = False
if not ok:
    try:
        err = proc.stderr.read().decode(errors="replace")
        print("QEMU STDERR:\n", err)
    except Exception:
        pass
    sys.exit(1)
print("PASS")
