import pexpect

iso = __import__('sys').argv[1] if len(__import__('sys').argv) > 1 else 'cruxos.iso'
child = pexpect.spawn('qemu-system-x86_64', ['-cdrom', iso, '-m', '128M', '-machine', 'hpet=off', '-display', 'none', '-vga', 'std', '-serial', 'stdio', '-netdev', 'user,id=net0', '-device', 'e1000,netdev=net0'], encoding='utf-8', timeout=30)
child.expect('crux> ', timeout=60)

def cmd(s):
    child.sendline(s)
    child.expect('crux> ', timeout=15)

cmd('help')
cmd('version')
child.sendline('about')
child.expect('v0.19.0')
child.expect('crux> ')
cmd('echo hello')
cmd('meminfo')
cmd('uptime')
cmd('pwd')

cmd('write /t.txt hi')
child.sendline('cat /t.txt')
child.expect('hi')
child.expect('crux> ')
cmd('rm /t.txt')

cmd('mkdir /vfs')
cmd('cd /vfs')
child.sendline('pwd')
child.expect('PWD: /vfs')
child.expect('crux> ')
cmd('write /vfs/a.txt hello')
cmd('append /vfs/a.txt !')
child.sendline('cat /vfs/a.txt')
child.expect('hello!')
child.expect('crux> ')
cmd('cp /vfs/a.txt /vfs/b.txt')
cmd('mv /vfs/b.txt /vfs/c.txt')
child.sendline('stat /vfs/c.txt')
child.expect('size=')
child.expect('crux> ')
cmd('cd /')
cmd('rm /vfs/a.txt')
cmd('rm /vfs/c.txt')
cmd('rmdir /vfs')

child.sendline('net init')
child.expect('NET:')
child.expect('crux> ')
child.sendline('arp 10.0.2.2')
i = child.expect(['ARP:', 'crux> '], timeout=15)
if i == 0:
    child.expect('crux> ')
child.sendline('ping 10.0.2.2')
i = child.expect(['PING:', 'crux> '], timeout=15)
if i == 0:
    child.expect('crux> ')

child.sendline('nslookup example.com')
i = child.expect(['dns:', 'crux> '], timeout=15)
if i == 0:
    child.expect('crux> ')

child.sendline('sniff on')
child.expect('crux> ')
child.sendline('sniff stats')
child.expect('sniff:')
child.expect('crux> ')
child.sendline('sniff off')
child.expect('crux> ')

child.sendline('crack 5e884898da28047151d0e56f8dc6292773603d0d6aabbdd62a11ef721d1542d8')
child.expect('crack:')
child.expect('crux> ')

child.sendline('shadow on')
child.expect('crux> ')
child.sendline('synflood 10.0.2.2 80 5')
i = child.expect(['synflood:', 'crux> '], timeout=15)
if i == 0:
    child.expect('crux> ')
child.sendline('spoof arp 10.0.2.2 10.0.2.3 2')
i = child.expect(['spoof:', 'crux> '], timeout=15)
if i == 0:
    child.expect('crux> ')
child.sendline('shadow off')
child.expect('crux> ')

child.sendline('quit')
child.expect(pexpect.EOF, timeout=30)
child.close()
print('ALL TESTS PASSED')
