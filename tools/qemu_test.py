import json, os, socket, subprocess, sys, time, threading

iso = sys.argv[1] if len(sys.argv) > 1 else "cruxos.iso"
qmp_path = "/tmp/cruxos-qmp.sock"
for p in (qmp_path,):
    try:
        os.remove(p)
    except FileNotFoundError:
        pass

proc = subprocess.Popen(
    ["qemu-system-x86_64", "-M", "q35", "-cdrom", iso, "-m", "256M",
     "-display", "none", "-serial", "stdio",
     "-qmp", "unix:" + qmp_path + ",server,nowait", "-no-reboot"],
    stdout=subprocess.PIPE, stderr=subprocess.PIPE)

out_chunks = []
def drain():
    try:
        while True:
            b = proc.stdout.read(4096)
            if not b:
                break
            out_chunks.append(b)
    except Exception:
        pass
t = threading.Thread(target=drain, daemon=True)
t.start()

for _ in range(100):
    if os.path.exists(qmp_path):
        break
    time.sleep(0.1)
else:
    proc.kill()
    t.join(timeout=2)
    out = b"".join(out_chunks).decode(errors="replace")
    print("=== SERIAL OUTPUT ===")
    print(out)
    print("=== END ===")
    print("FAIL: qmp socket not created")
    sys.exit(1)

s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(5)
s.connect(qmp_path)
try:
    s.recv(4096)
except Exception:
    pass
try:
    s.sendall(b'{"execute":"qmp_capabilities"}\n')
    s.recv(4096)
except Exception:
    pass

def monitor(cmd):
    payload = {"execute": "human-monitor-command", "arguments": {"command-line": cmd}}
    try:
        s.sendall((json.dumps(payload) + "\n").encode())
        time.sleep(0.1)
        try:
            s.recv(4096)
        except socket.timeout:
            pass
    except Exception:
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

time.sleep(5)
type_line("help")
time.sleep(1)
type_line("about")
time.sleep(1)
type_line("echo hello")
time.sleep(1)

monitor("quit")
time.sleep(2)
try:
    proc.wait(timeout=5)
except subprocess.TimeoutExpired:
    proc.kill()
    proc.wait(timeout=2)
try:
    s.close()
except Exception:
    pass
t.join(timeout=2)

out = b"".join(out_chunks).decode(errors="replace")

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
    err = proc.stderr.read().decode(errors="replace") if proc.stderr else ""
    print("QEMU STDERR:\n", err)
    print("QEMU RC:", proc.returncode)
    sys.exit(1)
print("PASS")
