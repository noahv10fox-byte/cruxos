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
type_line("mem")
time.sleep(1)
type_line("ticks")
time.sleep(1)
type_line("tasks")
time.sleep(1)
type_line("vm")
time.sleep(1)
type_line("vtest")
time.sleep(1)
type_line("user")
time.sleep(2)

# capture screen
payload = {"execute": "screendump", "arguments": {"filename": "/tmp/cruxos-screen.ppm"}}
try:
    s.sendall((json.dumps(payload) + "\n").encode())
    time.sleep(0.5)
    try:
        s.recv(4096)
    except socket.timeout:
        pass
except Exception:
    pass
time.sleep(2)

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

# PPM screen check
screen_ok = True
screen_msg = ""
try:
    with open("/tmp/cruxos-screen.ppm", "rb") as f:
        header = f.readline()
        # skip comments
        while True:
            line = f.readline()
            if not line.startswith(b"#"):
                wh = line
                break
        w, h = wh.split()
        w, h = int(w), int(h)
        maxv = f.readline()
        data = f.read()
    # tolerance color match
    def close(px, target, tol=40):
        return all(abs(px[i]-target[i]) <= tol for i in range(3))
    def any_close(px, targets, tol=40):
        return any(close(px, t, tol) for t in targets)
    # accept RGB and BGR interpretations
    BG = [(0x1a,0x27,0x44),(0x44,0x27,0x1a)]
    TEXT = [(0xc0,0xc0,0xc0)]
    PROMPT = [(0x4d,0xd0,0xe1),(0xe1,0xd0,0x4d)]
    n_bg = n_text = n_prompt = 0
    total = w * h
    for i in range(total):
        off = i * 3
        if off + 3 > len(data):
            break
        px = (data[off], data[off+1], data[off+2])
        if any_close(px, BG): n_bg += 1
        if any_close(px, TEXT): n_text += 1
        if any_close(px, PROMPT): n_prompt += 1
    print("SCREEN: %dx%d bg=%d text=%d prompt=%d" % (w, h, n_bg, n_text, n_prompt))
    if n_bg < total * 0.05:
        screen_ok = False
        screen_msg += "missing background pixels; "
    if n_text < 50:
        screen_ok = False
        screen_msg += "missing text pixels; "
    if n_prompt < 10:
        screen_ok = False
        screen_msg += "missing prompt pixels; "
except Exception as e:
    screen_ok = False
    screen_msg = "screen capture failed: %s" % e
    print("SCREEN ERROR:", e)

checks = [
    ("crux>", "prompt"),
    ("Commands:", "help header"),
    ("CruxOS v0.8.0", "about version"),
    ("hello", "echo output"),
    ("PMM: total=", "mem output"),
    ("ticks=", "ticks output"),
    ("Tasks:", "tasks header"),
    ("counter-a", "task listing"),
    ("VM: CR3=", "vm cr3"),
    ("vtest: map/write/read OK", "vtest map"),
    ("vtest: read-only #PF handled OK", "vtest pf"),
    ("Hello from ring 3", "user program"),
]
ok = True
for needle, label in checks:
    if needle not in out:
        print("FAIL: missing", label, repr(needle))
        ok = False
if not screen_ok:
    print("FAIL: screen", screen_msg)
    ok = False

if not ok:
    err = proc.stderr.read().decode(errors="replace") if proc.stderr else ""
    print("QEMU STDERR:\n", err)
    print("QEMU RC:", proc.returncode)
    sys.exit(1)
print("PASS")
