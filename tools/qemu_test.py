#!/usr/bin/env python3
import os, sys, socket, time, json, subprocess, re

ISO = sys.argv[1] if len(sys.argv) > 1 else 'cruxos.iso'
QMP_SOCK = '/tmp/cruxos_qemu_monitor.sock'
RESULTS = 'build/perf_results.txt'
SCREEN_DIR = 'build/screenshots'

def qmp_cmd(sock, cmd):
    try:
        sock.sendall((json.dumps(cmd) + '\n').encode())
        time.sleep(0.1)
        data = b''
        while True:
            try:
                chunk = sock.recv(4096)
                if not chunk:
                    break
                data += chunk
            except BlockingIOError:
                break
        return data.decode(errors='ignore')
    except Exception as e:
        return str(e)

def qmp_screendump(sock, path):
    qmp_cmd(sock, {"execute": "screendump", "arguments": {"filename": path}})
    time.sleep(0.3)

def wait_for(sock_path, timeout=10):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(sock_path):
            return True
        time.sleep(0.2)
    return False

def read_ser(ser_path):
    try:
        with open(ser_path, 'rb') as f:
            return f.read().decode(errors='ignore')
    except Exception:
        return ''

def send_key(qmp, key, hold=0.05):
    # key: e.g. "a", "ret", "f3"
    qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": key}]}})
    time.sleep(hold)

def send_text_line(ser_fd, text):
    for ch in text:
        ser_fd.write(ch.encode())
        ser_fd.flush()
        time.sleep(0.03)
    ser_fd.write(b'\n')
    ser_fd.flush()
    time.sleep(0.4)

def parse_ticks(output):
    # find last "ticks=<n>"
    m = None
    for m in re.finditer(r'ticks=(\d+)', output):
        pass
    if m:
        return int(m.group(1))
    return None

def parse_perf(output):
    # parse last perf block
    res = {}
    # take last perf block
    blocks = output.split('perf:')
    if len(blocks) < 2:
        return res
    block = blocks[-1]
    for key, pat in [('fps', r'fps:\s*(\d+)'),
                     ('frame_ms', r'frame:\s*(\d+)\s*ms'),
                     ('input_latency_ms', r'input latency:\s*(\d+)\s*ms'),
                     ('pit_rate', r'pit rate:\s*(\d+)\s*Hz'),
                     ('ticks', r'ticks:\s*(\d+)')]:
        m = re.search(pat, block)
        if m:
            res[key] = int(m.group(1))
    return res

def main():
    os.makedirs(SCREEN_DIR, exist_ok=True)
    os.makedirs('build', exist_ok=True)

    ser_path = '/tmp/cruxos_serial.txt'
    try: os.unlink(ser_path)
    except: pass
    try: os.unlink(QMP_SOCK)
    except: pass

    qemu = [
        'qemu-system-x86_64',
        '-cdrom', ISO,
        '-m', '256M',
        '-smp', '1',
        '-serial', f'file:{ser_path}',
        '-monitor', f'unix:{QMP_SOCK},server,nowait',
        '-display', 'none',
        '-vga', 'std',
        '-no-reboot',
        '-device', 'isa-debug-exit,iobase=0xf4,iosize=0x04',
    ]

    print('[qemu_test] starting QEMU')
    proc = subprocess.Popen(qemu, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    if not wait_for(QMP_SOCK, timeout=15):
        print('[qemu_test] QMP socket not ready')
        proc.kill(); sys.exit(1)

    qmp = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    qmp.connect(QMP_SOCK)
    qmp.setblocking(False)
    # read greeting
    time.sleep(0.2)
    try: qmp.recv(4096)
    except: pass
    qmp_cmd(qmp, {"execute": "qmp_capabilities"})
    time.sleep(0.2)

    # open serial for writing commands
    # We'll use a pty-like approach: use QMP to send keys? No, easier to use -serial stdio in pipe.
    # But we already used file serial. Instead, interact via QMP send-key for typing is painful.
    # Better: use a second QEMU run approach? No. Let's instead use -serial unix socket.
    # Simpler: restart logic not needed; easier to just use the chardev socket.
    # But we already started. Let's kill and restart with proper serial socket.
    qmp.close()
    proc.terminate()
    try: proc.wait(timeout=3)
    except: proc.kill()

    # Restart with serial socket
    try: os.unlink(ser_path)
    except: pass
    try: os.unlink(QMP_SOCK)
    except: pass
    ser_sock_path = '/tmp/cruxos_ser.sock'
    try: os.unlink(ser_sock_path)
    except: pass

    qemu = [
        'qemu-system-x86_64',
        '-cdrom', ISO,
        '-m', '256M',
        '-smp', '1',
        '-chardev', f'socket,id=ser0,path={ser_sock_path},server=on,wait=off',
        '-serial', 'chardev:ser0',
        '-monitor', f'unix:{QMP_SOCK},server,nowait',
        '-display', 'none',
        '-vga', 'std',
        '-no-reboot',
        '-device', 'isa-debug-exit,iobase=0xf4,iosize=0x04',
    ]
    print('[qemu_test] starting QEMU (serial socket)')
    proc = subprocess.Popen(qemu, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    if not wait_for(QMP_SOCK, timeout=15):
        print('[qemu_test] QMP socket not ready')
        proc.kill(); sys.exit(1)
    if not wait_for(ser_sock_path, timeout=15):
        print('[qemu_test] serial socket not ready')
        proc.kill(); sys.exit(1)

    qmp = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    qmp.connect(QMP_SOCK)
    qmp.setblocking(False)
    time.sleep(0.2)
    try: qmp.recv(4096)
    except: pass
    qmp_cmd(qmp, {"execute": "qmp_capabilities"})
    time.sleep(0.2)

    ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    ser.connect(ser_sock_path)
    ser.setblocking(False)

    def ser_read():
        out = b''
        while True:
            try:
                chunk = ser.recv(4096)
                if not chunk: break
                out += chunk
            except BlockingIOError:
                break
            except Exception:
                break
        return out.decode(errors='ignore')

    def ser_send_line(text):
        for ch in text:
            try:
                ser.sendall(ch.encode())
            except Exception:
                pass
            time.sleep(0.03)
        try:
            ser.sendall(b'\n')
        except Exception:
            pass
        time.sleep(0.3)

    # Wait for boot prompt
    print('[qemu_test] waiting for boot...')
    boot_deadline = time.time() + 45
    buf = ''
    booted = False
    while time.time() < boot_deadline:
        buf += ser_read()
        if 'crux>' in buf or 'Type \'help\'' in buf or 'help' in buf.lower():
            # give it a moment to settle
            time.sleep(1)
            buf += ser_read()
            if 'crux>' in buf:
                booted = True
                break
        time.sleep(0.3)
    if not booted:
        # try once more after delay
        time.sleep(3)
        buf += ser_read()
        if 'crux>' not in buf:
            print('[qemu_test] boot prompt not seen')
            print('--- serial tail ---')
            print(buf[-2000:])
            qmp_screendump(qmp, os.path.join(SCREEN_DIR, 'boot_fail.png'))
            proc.terminate(); sys.exit(1)
    print('[qemu_test] booted')

    results = {}
    results['boot'] = 'ok'

    # --- tick rate measurement ---
    print('[qemu_test] measuring tick rate...')
    ser_send_line('ticks')
    time.sleep(0.5)
    buf += ser_read()
    t1 = parse_ticks(buf)
    wall1 = time.time()
    time.sleep(2.0)
    ser_send_line('ticks')
    time.sleep(0.5)
    buf += ser_read()
    t2 = parse_ticks(buf)
    wall2 = time.time()
    tick_rate = None
    if t1 is not None and t2 is not None and t2 >= t1:
        dt = wall2 - wall1
        if dt > 0:
            tick_rate = (t2 - t1) / dt
    results['ticks_t1'] = t1
    results['ticks_t2'] = t2
    results['tick_rate_hz'] = round(tick_rate, 2) if tick_rate else None
    print(f'[qemu_test] ticks t1={t1} t2={t2} rate={tick_rate}')

    # --- perf / bench measurement ---
    print('[qemu_test] measuring perf...')
    ser_send_line('perf')
    time.sleep(1.0)
    buf += ser_read()
    perf1 = parse_perf(buf)
    # run bench to get fps during rendering
    ser_send_line('bench')
    time.sleep(2.0)
    buf += ser_read()
    # capture perf after bench
    ser_send_line('perf')
    time.sleep(1.0)
    buf += ser_read()
    perf2 = parse_perf(buf)
    results['perf_initial'] = perf1
    results['perf_after_bench'] = perf2
    # pick best/last
    perf = perf2 if perf2 else perf1
    results['fps'] = perf.get('fps')
    results['frame_ms'] = perf.get('frame_ms')
    results['input_latency_ms'] = perf.get('input_latency_ms')
    results['pit_rate_reported'] = perf.get('pit_rate')
    print(f'[qemu_test] perf: {perf}')

    # --- input latency measurement: send a key then read perf ---
    print('[qemu_test] measuring input latency...')
    # type a harmless key via serial (will be processed by shell/desktop)
    ser_send_line('echo latency-test')
    time.sleep(0.5)
    buf += ser_read()
    ser_send_line('perf')
    time.sleep(1.0)
    buf += ser_read()
    perf_lat = parse_perf(buf)
    results['perf_after_input'] = perf_lat
    # also simulate keyboard via QMP
    send_key(qmp, 'a')
    time.sleep(0.2)
    send_key(qmp, 'ret')
    time.sleep(0.5)
    buf += ser_read()
    ser_send_line('perf')
    time.sleep(1.0)
    buf += ser_read()
    perf_lat2 = parse_perf(buf)
    results['perf_after_qmp_key'] = perf_lat2
    # use the max observed input latency as reported (it's a real sampled value)
    lat_candidates = [p.get('input_latency_ms') for p in [perf, perf_lat, perf_lat2] if p.get('input_latency_ms') is not None]
    results['input_latency_observed_ms'] = max(lat_candidates) if lat_candidates else None
    print(f'[qemu_test] input latency observed: {results["input_latency_observed_ms"]}')

    # --- screenshots ---
    print('[qemu_test] capturing screenshots...')
    # desktop baseline
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '01-desktop.png'))

    # open terminal: click dock icon area via mouse? Easier to use serial command? No direct command.
    # Use QMP mouse move/click. Dock is at bottom; terminal is first icon.
    # Move mouse to bottom-center-left for terminal icon
    def mouse_move_abs(x, y):
        # QMP input-send-event with abs
        qmp_cmd(qmp, {"execute": "input-send-event", "arguments": {"events": [
            {"type": "abs", "data": {"axis": "x", "value": x}},
            {"type": "abs", "data": {"axis": "y", "value": y}},
        ]}})
        time.sleep(0.1)
    def mouse_click(x, y):
        mouse_move_abs(x, y)
        time.sleep(0.1)
        qmp_cmd(qmp, {"execute": "input-send-event", "arguments": {"events": [
            {"type": "btn", "data": {"down": True, "button": "left"}},
        ]}})
        time.sleep(0.05)
        qmp_cmd(qmp, {"execute": "input-send-event", "arguments": {"events": [
            {"type": "btn", "data": {"down": False, "button": "left"}},
        ]}})
        time.sleep(0.3)

    # screen 1024x768 typical; dock icons centered near bottom
    # Try to click terminal icon (approx center-bottom). We'll try a few positions.
    # Better: use keys/shortcuts. F3 opens Mission Control. F4 notification center.
    # For terminal/files we can use spotlight (F2) or click dock.
    # Let's use F2 spotlight to open Terminal
    send_key(qmp, 'f2')
    time.sleep(0.5)
    for ch in 'terminal':
        send_key(qmp, ch)
        time.sleep(0.05)
    time.sleep(0.3)
    send_key(qmp, 'ret')
    time.sleep(1.0)
    buf += ser_read()
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '02-terminal.png'))

    # open Files via spotlight
    send_key(qmp, 'f2')
    time.sleep(0.5)
    # clear previous text
    for _ in range(10):
        send_key(qmp, 'backspace')
        time.sleep(0.02)
    for ch in 'files':
        send_key(qmp, ch)
        time.sleep(0.05)
    time.sleep(0.3)
    send_key(qmp, 'ret')
    time.sleep(1.0)
    buf += ser_read()
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '03-files.png'))

    # Mission Control F3
    send_key(qmp, 'f3')
    time.sleep(0.8)
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '04-mission-control.png'))
    send_key(qmp, 'esc')
    time.sleep(0.3)

    # desktop switch: move to workspace 2 and back
    # use ctrl+right or click desk tab; try key combo
    qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
        {"type": "qcode", "data": "ctrl"},
        {"type": "qcode", "data": "right"},
    ]}})
    time.sleep(0.8)
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '05-desktop-switch.png'))
    # back
    qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
        {"type": "qcode", "data": "ctrl"},
        {"type": "qcode", "data": "left"},
    ]}})
    time.sleep(0.5)

    # also capture perf screen via terminal command output context (activity-like)
    ser_send_line('perf')
    time.sleep(1.0)
    buf += ser_read()

    # --- write results file ---
    results['screenshots'] = sorted(os.listdir(SCREEN_DIR))
    lines = []
    lines.append('CruxOS v0.36.0 performance results')
    lines.append('===================================')
    lines.append(f"boot: {results.get('boot')}")
    lines.append(f"ticks_t1: {results.get('ticks_t1')}")
    lines.append(f"ticks_t2: {results.get('ticks_t2')}")
    lines.append(f"tick_rate_hz: {results.get('tick_rate_hz')}")
    lines.append(f"fps: {results.get('fps')}")
    lines.append(f"frame_ms: {results.get('frame_ms')}")
    lines.append(f"input_latency_ms (reported): {results.get('input_latency_ms')}")
    lines.append(f"input_latency_observed_ms: {results.get('input_latency_observed_ms')}")
    lines.append(f"pit_rate_reported: {results.get('pit_rate_reported')}")
    lines.append(f"perf_initial: {results.get('perf_initial')}")
    lines.append(f"perf_after_bench: {results.get('perf_after_bench')}")
    lines.append(f"perf_after_input: {results.get('perf_after_input')}")
    lines.append(f"perf_after_qmp_key: {results.get('perf_after_qmp_key')}")
    lines.append(f"screenshots: {results.get('screenshots')}")
    lines.append('')
    report = '\n'.join(lines)
    with open(RESULTS, 'w') as f:
        f.write(report)
    print(report)

    # --- pass/fail ---
    ok = True
    rate = results.get('tick_rate_hz')
    if rate is None:
        print('[qemu_test] FAIL: could not measure tick rate')
        ok = False
    else:
        # accept 1000Hz target with 5% tolerance; also accept 500Hz if kernel reports 500 (fallback case)
        # but requirement says "fail if tick rate deviates >5% from 1000 Hz" unless we dropped to 500 and documented.
        # We'll enforce 1000Hz +/-5% as the primary target.
        target = 1000.0
        lo = target * 0.95
        hi = target * 1.05
        if not (lo <= rate <= hi):
            print(f'[qemu_test] FAIL: tick rate {rate} Hz outside {lo}-{hi} Hz (1000Hz +/-5%)')
            ok = False
        else:
            print(f'[qemu_test] PASS: tick rate {rate} Hz within 5% of 1000 Hz')

    fps = results.get('fps')
    if fps is None:
        print('[qemu_test] WARN: fps not parsed from perf output')
        # do not hard fail if perf format unexpected, but try
        # treat as fail per requirement
        print('[qemu_test] FAIL: fps missing')
        ok = False
    else:
        if fps < 100:
            print(f'[qemu_test] FAIL: fps {fps} < 100')
            ok = False
        else:
            print(f'[qemu_test] PASS: fps {fps} >= 100')

    # cleanup
    try:
        ser.close()
    except: pass
    try:
        qmp.close()
    except: pass
    proc.terminate()
    try:
        proc.wait(timeout=5)
    except:
        proc.kill()

    if not ok:
        sys.exit(1)
    print('[qemu_test] ALL CHECKS PASSED')
    sys.exit(0)

if __name__ == '__main__':
    main()
