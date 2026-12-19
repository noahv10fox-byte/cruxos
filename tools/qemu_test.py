#!/usr/bin/env python3
import os, sys, socket, time, json, subprocess, re

ISO = sys.argv[1] if len(sys.argv) > 1 else 'cruxos.iso'
QMP_SOCK = '/tmp/cruxos_qemu_monitor.sock'
SER_SOCK = '/tmp/cruxos_ser.sock'

def wait_for(path, timeout=20):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(path): return True
        time.sleep(0.2)
    return False

def main():
    os.makedirs('build', exist_ok=True)
    os.makedirs('build/screenshots', exist_ok=True)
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
        out,err = proc.communicate(timeout=5)
        print('stdout:', out.decode(errors='replace')[:2000])
        print('stderr:', err.decode(errors='replace')[:2000])
        proc.kill(); sys.exit(1)

    qmp = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    qmp.connect(QMP_SOCK); qmp.setblocking(False)
    time.sleep(0.3)
    try: qmp.recv(4096)
    except: pass
    qmp.sendall(b'{"execute":"qmp_capabilities"}\n')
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
        return out.decode(errors='replace')

    buf = ''
    booted = False
    deadline = time.time() + 60
    while time.time() < deadline:
        buf += ser_read()
        if 'crux>' in buf:
            time.sleep(1); buf += ser_read(); booted = True; break
        time.sleep(0.3)
    if not booted:
        print('[qemu_test] boot prompt not seen after 60s')
        print('--- serial output ---')
        print(buf[-4000:])
        proc.terminate(); sys.exit(1)
    print('[qemu_test] booted OK')
    print('--- serial tail ---')
    print(buf[-500:])

    # send ticks command
    for ch in 'ticks':
        ser.sendall(ch.encode()); time.sleep(0.02)
    ser.sendall(b'\n'); time.sleep(1)
    buf += ser_read()
    print('--- after ticks ---')
    print(buf[-300:])
    m = re.search(r'ticks=(\d+)', buf)
    if m:
        print(f'[qemu_test] ticks={m.group(1)}')
    else:
        print('[qemu_test] no ticks= found')

    proc.terminate()
    try: proc.wait(timeout=5)
    except: proc.kill()
    print('[qemu_test] DONE')
    sys.exit(0)

if __name__ == '__main__':
    main()
