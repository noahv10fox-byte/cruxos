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
        time.sleep(0.3)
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
    r = qmp_cmd(sock, {"execute": "screendump", "arguments": {"filename": path}})
    time.sleep(0.5)
    return r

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
    time.sleep(0.5)
    try: qmp.recv(4096)
    except: pass
    qmp_cmd(qmp, {"execute": "qmp_capabilities"})
    time.sleep(0.3)

    ser = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    ser.connect(SER_SOCK); ser.setblocking(False)

    def ser_read(timeout=0.5):
        out = b''
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                chunk = ser.recv(4096)
                if chunk:
                    out += chunk
                    continue
            except BlockingIOError: pass
            except Exception: pass
            time.sleep(0.05)
        return out.decode(errors='ignore')

    def ser_send(text):
        for ch in text:
            ser.sendall(ch.encode()); time.sleep(0.05)
        ser.sendall(b'\r')
        time.sleep(0.8)

    debug = []
    # boot
    print('[qemu_test] waiting for boot...')
    buf = ''
    booted = False
    deadline = time.time() + 60
    while time.time() < deadline:
        chunk = ser_read(0.3)
        buf += chunk
        if 'crux>' in buf:
            time.sleep(1); buf += ser_read(1.0); booted = True; break
        time.sleep(0.2)
    if not booted:
        print('[qemu_test] boot prompt not seen')
        debug.append('BOOT FAIL: ' + repr(buf[-500:]))
        qmp_screendump(qmp, os.path.join(SCREEN_DIR, 'boot_fail.png'))
        proc.terminate(); sys.exit(1)
    print('[qemu_test] booted')
    debug.append('BOOT OK, buf len=' + str(len(buf)))
    debug.append('BOOT TAIL: ' + repr(buf[-200:]))

    # tick rate
    print('[qemu_test] measuring tick rate...')
    ser_send('ticks')
    resp = ser_read(2.0)
    buf += resp
    debug.append('TICKS1: ' + repr(resp[:200]))
    m = None
    for m in re.finditer(r'ticks=(\d+)', buf): pass
    t1 = int(m.group(1)) if m else None
    wall1 = time.time()
    time.sleep(3.0)
    ser_send('ticks')
    resp = ser_read(2.0)
    buf += resp
    debug.append('TICKS2: ' + repr(resp[:200]))
    m = None
    for m in re.finditer(r'ticks=(\d+)', buf): pass
    t2 = int(m.group(1)) if m else None
    wall2 = time.time()
    tick_rate = (t2-t1)/(wall2-wall1) if (t1 is not None and t2 is not None and t2>=t1 and wall2>wall1) else None
    debug.append(f't1={t1} t2={t2} rate={tick_rate}')

    # bench
    print('[qemu_test] bench...')
    ser_send('bench')
    resp = ser_read(5.0)
    buf += resp
    debug.append('BENCH: ' + repr(resp[:300]))
    time.sleep(2.0)
    buf += ser_read(2.0)

    # perf
    print('[qemu_test] perf...')
    ser_send('perf')
    resp = ser_read(2.0)
    buf += resp
    debug.append('PERF: ' + repr(resp[:500]))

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
    debug.append(f'perf={perf}')

    # screenshots
    print('[qemu_test] screenshots...')
    ss_ok = []
    try:
        r = qmp_screendump(qmp, os.path.join(SCREEN_DIR, '01-desktop.png'))
        debug.append('SS1: ' + repr(r[:100]))
        if os.path.exists(os.path.join(SCREEN_DIR, '01-desktop.png')):
            ss_ok.append('01-desktop.png')
        def sk(k):
            qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": k}]}})
            time.sleep(0.2)
        sk('f2'); time.sleep(0.4)
        for ch in 'terminal': sk(ch)
        time.sleep(0.2); sk('ret'); time.sleep(1.2)
        r = qmp_screendump(qmp, os.path.join(SCREEN_DIR, '02-terminal.png'))
        debug.append('SS2: ' + repr(r[:100]))
        if os.path.exists(os.path.join(SCREEN_DIR, '02-terminal.png')):
            ss_ok.append('02-terminal.png')
        sk('f2'); time.sleep(0.4)
        for _ in range(12): sk('backspace')
        for ch in 'files': sk(ch)
        time.sleep(0.2); sk('ret'); time.sleep(1.2)
        r = qmp_screendump(qmp, os.path.join(SCREEN_DIR, '03-files.png'))
        debug.append('SS3: ' + repr(r[:100]))
        if os.path.exists(os.path.join(SCREEN_DIR, '03-files.png')):
            ss_ok.append('03-files.png')
        sk('f3'); time.sleep(1.0)
        r = qmp_screendump(qmp, os.path.join(SCREEN_DIR, '04-mission-control.png'))
        debug.append('SS4: ' + repr(r[:100]))
        if os.path.exists(os.path.join(SCREEN_DIR, '04-mission-control.png')):
            ss_ok.append('04-mission-control.png')
        sk('esc'); time.sleep(0.3)
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
            {"type": "qcode", "data": "ctrl"}, {"type": "qcode", "data": "right"}]}})
        time.sleep(1.0)
        r = qmp_screendump(qmp, os.path.join(SCREEN_DIR, '05-desktop-switch.png'))
        debug.append('SS5: ' + repr(r[:100]))
        if os.path.exists(os.path.join(SCREEN_DIR, '05-desktop-switch.png')):
            ss_ok.append('05-desktop-switch.png')
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [
            {"type": "qcode", "data": "ctrl"}, {"type": "qcode", "data": "left"}]}})
        time.sleep(0.3)
    except Exception as e:
        debug.append('SS ERROR: ' + str(e))
    debug.append('screenshots: ' + str(ss_ok))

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
        f'screenshots: {ss_ok}',
        '',
        '=== DEBUG ===',
    ] + debug
    report = '\n'.join(lines)
    with open(RESULTS, 'w') as f: f.write(report)
    print('===PERF_REPORT===')
    print(report)
    print('===END_REPORT===')

    print('[qemu_test] DONE')
    try: ser.close()
    except: pass
    try: qmp.close()
    except: pass
    proc.terminate()
    try: proc.wait(timeout=5)
    except: proc.kill()
    sys.exit(0)

if __name__ == '__main__':
    main()
