#!/usr/bin/env python3
import os, sys, socket, time, json, subprocess, re

ISO = sys.argv[1] if len(sys.argv) > 1 else 'cruxos.iso'
QMP_SOCK = '/tmp/cruxos_qemu_monitor.sock'
SER_SOCK = '/tmp/cruxos_ser.sock'
SCREEN_DIR = 'build/screenshots'

def wait_for(path, timeout=20):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.exists(path): return True
        time.sleep(0.2)
    return False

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
        print('[qemu_test] boot prompt not seen')
        print(buf[-4000:])
        proc.terminate(); sys.exit(1)
    print('[qemu_test] booted OK')

    # screenshot desktop
    print('[qemu_test] screenshot 01-desktop...')
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '01-desktop.png'))
    print('[qemu_test] screenshot done')

    # spotlight terminal
    print('[qemu_test] opening terminal via spotlight...')
    def send_key(k):
        qmp_cmd(qmp, {"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": k}]}})
        time.sleep(0.2)
    send_key('f2'); time.sleep(0.4)
    for ch in 'terminal': send_key(ch)
    time.sleep(0.2); send_key('ret'); time.sleep(1.2)
    print('[qemu_test] screenshot 02-terminal...')
    qmp_screendump(qmp, os.path.join(SCREEN_DIR, '02-terminal.png'))
    print('[qemu_test] done')

    proc.terminate()
    try: proc.wait(timeout=5)
    except: proc.kill()
    print('[qemu_test] DONE')
    sys.exit(0)

if __name__ == '__main__':
    main()
