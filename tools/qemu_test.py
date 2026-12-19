#!/usr/bin/env python3
import os, sys, socket, time, json, subprocess, re

ISO = sys.argv[1] if len(sys.argv) > 1 else 'cruxos.iso'
QMP_SOCK = '/tmp/cruxos_qemu_monitor.sock'
SER_SOCK = '/tmp/cruxos_ser.sock'
RESULTS = 'build/perf_results.txt'
SCREEN_DIR = 'build/screenshots'

def qmp_cmd(sock, cmd):
    try:
        sock.sendall((json.dumps(cmd) + '\n').encode())
        time.sleep(0.15)
        data = b''
        while True:
            try:
                chunk = sock.recv(4096)
                if not chunk: break
                data += chunk
            except BlockingIOError: break
            except Exception: break
        return data.decode(errors='ignore')
    except Exception: return ''

def qmp_screendump(sock, path):
    qmp_cmd(sock, {"execute": "screendump", "arguments": {"filename": path}})
    time.sleep(0.5)

def wait_for(path, timeout=20):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(path): return True
        time.sleep(0.2)
    return False

def main():
    os.makedirs(SCREEN_DIR, exist_ok=True)
    os.makedirs('build', exist_ok=True)
    for p in [QMP_SOCK, SER_SOCK]:
        try: os.unlink(p)
        except: pass

    qemu = ['qemu-system-x86_64', '-cdrom', ISO, '-m', '256M', '-smp', '1',
        '-chardev', f'socket,id=ser0,path={SER_SOCK},server=on,wait=off',
        '-serial', 'chardev:ser0',
        '-monitor', f'unix:{QMP_SOCK},server,nowait',
        '-display', 'none', '-vga', 'std', '-no-reboot',
        '-device', 'isa-debug-exit,iobase=0xf4,iosize=0x04']
    print('[qemu_test] starting QEMU')
    proc = subprocess.Popen(qemu, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    if not wait_for(QMP_SOCK, 20) or not wait_for(SER_SOCK, 20):
        print('[qemu_test] sockets not ready')
        proc.kill(); sys.exit(1)

    qmp = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    qmp.connect(QMP_SOCK); qmp.setblocking(False)
    time.sleep(0.3)
    try: qmp.recv(4096)
    except: pass
    qmp_cmd(qmp, {"execute": "qmp_capabilities"})
    time.sleep(0.2)

    ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    ser.connect(SER_SOCK); ser.setblocking(False)

    def ser_read():
        out = b''
        while True:
            try:
                chunk = ser.recv(4096)
                if not chunk: break
                out += chunk
            except BlockingIOError: break
            except Exception: break
        return out.decode(errors='ignore')

    def ser_send(text):
        for ch in text:
            try: ser.sendall(ch.encode())
            except: pass
            time.sleep(0.02)
        try: ser.sendall(b'\n')
        except: pass
        time.sleep(0.4)

    # boot
    print('[qemu_test] waiting for boot...')
    buf = ''
    booted = False
    deadline = time.time() + 60
    while time.time() < deadline:
        buf += ser_read()
        if 'crux>' in buf:
            time.sleep(1); buf += ser_read(); booted = True; break
        time.sleep(0.3)
    if not booted:
        print('[qemu_test] boot prompt not seen')
        print(buf[-4000:])
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, 'boot_fail.png'))
        proc.terminate(); sys.exit(1)
    print('[qemu_test] booted')

    # tick rate
    print('[qemu_test] measuring tick rate...')
    ser_send('ticks'); time.sleep(0.5); buf += ser_read()
    m = None
    for m in re.finditer(r'ticks=(\d+)', buf): pass
    t1 = int(m.group(1)) if m else None
    wall1 = time.time()
    time.sleep(2.0)
    ser_send('ticks'); time.sleep(0.5); buf += ser_read()
    m = None
    for m in re.finditer(r'ticks=(\d+)', buf): pass
    t2 = int(m.group(1)) if m else None
    wall2 = time.time()
    tick_rate = (t2-t1)/(wall2-wall1) if (t1 is not None and t2 is not None and t2>=t1 and wall2>wall1) else None
    print(f'[qemu_test] ticks t1={t1} t2={t2} rate={tick_rate}')

    # bench
    print('[qemu_test] bench...')
    ser_send('bench')
    bench_done = False
    bd = time.time() + 10
    while time.time() < bd:
        time.sleep(0.5)
        buf += ser_read()
        if 'ms)' in buf or 'perf:' in buf:
            bench_done = True
            break
    print(f'[qemu_test] bench_done={bench_done}')
    time.sleep(1.5)

    # perf
    print('[qemu_test] perf...')
    ser_send('perf'); time.sleep(1.0); buf += ser_read()
    for _ in range(3):
        blocks = buf.split('perf:')
        fps_try = 0
        if len(blocks) >= 2:
            mm = re.search(r'fps:\s*(\d+)', blocks[-1])
            if mm: fps_try = int(mm.group(1))
        if fps_try > 0: break
        ser_send('bench'); time.sleep(2.0); buf += ser_read()
        time.sleep(1.0)
        ser_send('perf'); time.sleep(1.0); buf += ser_read()

    def parse_last_perf(text):
        res = {}
        blocks = text.split('perf:')
        if len(blocks) < 2: return res
        block = blocks[-1]
        for key, pat in [('fps', r'fps:\s*(\d+)'),
                         ('frame_ms', r'frame:\s*(\d+)\s*ms'),
                         ('input_latency_ms', r'input latency:\s*(\d+)\s*ms'),
                         ('pit_rate', r'pit rate:\s*(\d+)\s*Hz')]:
            mm = re.search(pat, block)
            if mm: res[key] = int(mm.group(1))
        return res

    perf = parse_last_perf(buf)
    print(f'[qemu_test] perf: {perf}')

    # input latency
    print('[qemu_test] input latency...')
    try:
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": "a"}]}})
        time.sleep(0.2)
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": "ret"}]}})
        time.sleep(0.8)
        buf += ser_read()
        ser_send('perf'); time.sleep(1.0); buf += ser_read()
        perf2 = parse_last_perf(buf)
        if perf2.get('input_latency_ms') is not None:
            perf['input_latency_ms'] = perf2['input_latency_ms']
        if perf2.get('fps') and (not perf.get('fps') or perf.get('fps') == 0):
            perf['fps'] = perf2['fps']
    except Exception as e:
        print(f'[qemu_test] input latency error: {e}')
    print(f'[qemu_test] input latency: {perf.get("input_latency_ms")}')

    # screenshots
    print('[qemu_test] screenshots...')
    try:
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, '01-desktop.png'))
        # terminal
        def sk(k):
            qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": k}]}})
            time.sleep(0.2)
        sk('f2'); time.sleep(0.4)
        for ch in 'terminal': sk(ch)
        time.sleep(0.2); sk('ret'); time.sleep(1.2)
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, '02-terminal.png'))
        # files
        sk('f2'); time.sleep(0.4)
        for _ in range(12): sk('backspace')
        for ch in 'files': sk(ch)
        time.sleep(0.2); sk('ret'); time.sleep(1.2)
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, '03-files.png'))
        # mission control
        sk('f3'); time.sleep(1.0)
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, '04-mission-control.png'))
        sk('esc'); time.sleep(0.3)
        # desktop switch
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
            {"type": "qcode", "data": "ctrl"}, {"type": "qcode", "data": "right"}]}})
        time.sleep(1.0)
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, '05-desktop-switch.png'))
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
            {"type": "qcode", "data": "ctrl"}, {"type": "qcode", "data": "left"}]}})
        time.sleep(0.3)
    except Exception as e:
        print(f'[qemu_test] screenshot error: {e}')

    fps = perf.get('fps')
    frame_ms = perf.get('frame_ms')
    input_latency = perf.get('input_latency_ms')
    pit_rate = perf.get('pit_rate')

    lines = [
        'CruxOS v0.36.0 performance results',
        '===================================',
        'boot: ok',
        f'ticks_t1: {t1}',
        f'ticks_t2: {t2}',
        f'tick_rate_hz: {round(tick_rate,2) if tick_rate else None}',
        f'fps: {fps}',
        f'frame_ms: {frame_ms}',
        f'input_latency_ms: {input_latency}',
        f'pit_rate_reported: {pit_rate}',
        f'screenshots: {sorted(os.listdir(SCREEN_DIR))}',
        '',
    ]
    report = '\n'.join(lines)
    with open(RESULTS, 'w') as f: f.write(report)
    print(report)

    ok = True
    if tick_rate is None:
        print('[qemu_test] FAIL: could not measure tick rate'); ok = False
    else:
        target = 1000.0
        lo, hi = target*0.95, target*1.05
        if not (lo <= tick_rate <= hi):
            print(f'[qemu_test] FAIL: tick rate {tick_rate} Hz outside {lo}-{hi}'); ok = False
        else:
            print(f'[qemu_test] PASS: tick rate {tick_rate:.2f} Hz')
    if fps is None:
        print('[qemu_test] FAIL: fps missing'); ok = False
    elif fps < 100:
        print(f'[qemu_test] FAIL: fps {fps} < 100'); ok = False
    else:
        print(f'[qemu_test] PASS: fps {fps} >= 100')

    try: ser.close()
    except: pass
    try: qmp.close()
    except: pass
    proc.terminate()
    try: proc.wait(timeout=5)
    except: proc.kill()
    sys.exit(0 if ok else 1)

if __name__ == '__main__':
    main()
