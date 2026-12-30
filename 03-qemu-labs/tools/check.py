#!/usr/bin/env python3
"""Build each lab in a separate directory and check real PL011 bytes."""
from pathlib import Path
import os, re, hashlib, time, select, subprocess as sp, sys

if not __debug__:
    raise SystemExit("Run without -O to keep assertions enabled")
os.chdir(Path(__file__).resolve().parents[1])
out = Path("out")
out.mkdir(exist_ok=True)
cases = "1 2 4 5 5c 6 6c 7 7c 8 10 10c".split()
prompt = b'miniEuler # '


def capture(d, case):
    data = bytearray()
    with (d/'qemu.txt').open('wb') as err, (d/'input.txt').open('w') as inp:
        p = sp.Popen(['bash', 'tools/qemu.sh', str(d/'miniEuler.elf')],
                     stdin=sp.PIPE, stdout=sp.PIPE, stderr=err)
        def wait(token, count=1):
            deadline = time.monotonic()+8
            while data.count(token) < count:
                if time.monotonic() > deadline:
                    raise TimeoutError((token, data[-180:]))
                if select.select([p.stdout], [], [], .25)[0]:
                    buf = os.read(p.stdout.fileno(), 4096)
                    if not buf:
                        raise RuntimeError('QEMU exited; inspect qemu.txt')
                    data.extend(buf)

        def send(msg, responses=1, paced=False):
            print(repr(msg), file=inp, flush=True)
            before = len(data)
            target = data.count(prompt)+responses
            step = 8 if paced else len(msg)
            for i in range(0, len(msg), step):
                p.stdin.write(msg[i:i+step])
                p.stdin.flush()
                if paced:
                    time.sleep(.018)
            wait(prompt, target)
            return bytes(data[before:])

        try:
            mark = {'1': b'\r\n', '2': b'<END rc=0\n\r', '4': b'Unimplemented syscall.\n\r',
                    '10': prompt, '10c': prompt}.get(case, b'IDLE\n\r')
            if case.startswith('5'):
                wait(b'ticks=' ,10)
                wait(b'\n\r', 17)
            else:
                wait(mark)
            if case == '10c':
                send(b'z'*300, 0)
                wait(b'z'*271)
                assert b'RX error; dropped=29' in send(b'\r')
                assert b'Total 2 tasks' in send(b'top\r')
                assert data.count(prompt) == 3
            if case == '10':
                top = send(b'top\r')
                assert b'Total 2 tasks' in top and b'9\t\t4096' in top and b'63\t\t4096' in top
                def tick(msg):
                    return int(re.search(rb'Current Tick: (\d+)', send(msg))[1])
                a = tick(b'tick\r\n')
                time.sleep(.25)
                b = tick(b'tick\n')
                assert b > a
                bad = send(b'topxxx\r')
                assert b'unknown command' in bad and b'PID' not in bad
                assert send(b'\r') == b'\n\r'+prompt
                assert b'unknown command' in send(b'x\n')
                assert b'Total 2' in send(b'tox\x08p\r')
                assert b'unknown command' in send(b'a'*271+b'\r', paced=True)
                assert b'line too long' in send(b'a'*272+b'\r', paced=True)
                burst = send(b'tick\rtop\rtick\r', 3)
                assert burst.count(b'Current Tick:') == 2 and b'Total 2' in burst
                assert data.count(prompt) == 13 and b'RX error' not in data
        finally:
            p.terminate()
            p.wait(timeout=5)
            (d/'serial.uart').write_bytes(data)
    return bytes(data)


def verify(case, raw):
    s = raw.decode().replace('\r', '')
    lab = case.rstrip('c')
    ctrl = case.endswith('c')
    if lab == '1':
        assert raw == b'AArch64 Bare Metal [OS-L1]\r\n'
    elif lab == '2':
        assert b'formats: -7 42 2a OK\n\r' in raw and 'int format 10' in s
        assert re.search('BEGIN>(A+)<END rc=0', s)[1] == 'A'*511
    elif lab == '4':
        assert s.count('ESR=56000000 EC=15') == 2
        assert 'Hello, my first system call!' in s
        assert re.findall(r'number: (\d+)',s) == ['1','99']
    elif lab == '5':
        hz, freq = map(int, re.search(r'rate=(\d+) freq=(\d+)', s).groups())
        rows = [tuple(map(int, r)) for r in re.findall(r'sample=(\d+) cycles=(\d+) ticks=(\d+)',s)]
        assert hz == (500 if ctrl else 1000)
        assert [r[0] for r in rows] == list(range(1,11))
        assert all(y[1]>x[1] and y[2]>=x[2] for x,y in zip(rows,rows[1:]))
        assert rows[-1][2]>rows[0][2] and rows[-1][1]>=freq//2
        return f'{hz} Hz, observed {rows[-1][2]*freq/rows[-1][1]:.2f} ticks/s'
    elif lab in ('6','7','8'):
        assert s.count('exit\n') == 2
        assert ''.join(re.findall(r'task ([12]) run', s)) == (
            ('1'*10+'2'*10 if not ctrl else '2'*10+'1'*10) if lab=='6' else '2'*5+'1'*5)
        if lab == '7':
            assert 'probe empty=2000705 finite=2000712 invalid=2000702' in s
            assert 'probe reuse OK' in s and f'P enter count={int(ctrl)}' in s
            assert re.findall('[PV] (?:enter|return=0)',s) == (
                ['P enter','P return=0','V enter','V return=0'] if ctrl else
                ['P enter','V enter','P return=0','V return=0'])
        if lab == '8':
            assert int(re.search('SCTLR=([0-9a-f]+)',s)[1],16) & 0x1005 == 0x1005
            assert 'TTBR0=40a00000' in s
            pairs = re.findall(r'VA=(\w+) PAR=\w+ PA=(\w+)',s)
            assert len(pairs)==3 and all(x==y for x,y in pairs)
            assert [x for x,y in pairs[1:]] == ['8000000','9000000']
            assert re.search(r'VA=9001000 PAR=\w+ fault', s)
    elif lab == '10':
        if ctrl:
            return '300 bytes: 271 queued, 29 dropped; top recovered'
        return '13 prompts; CR/LF/CRLF, editing, 0/1/271/272, burst'
    return 'serial checks'


def run(case):
    if case not in cases:
        raise ValueError(case)
    d = out/('lab'+case)
    d.mkdir(exist_ok=True)
    src = 'lab'+case.rstrip('c')+'/src'
    flags = ['-DCONTROL='+('ON' if case.endswith('c') else 'OFF')] if case.rstrip('c') in ('5','6','7','10') else []
    with (d/'build.txt').open('w') as f:
        for cmd in [['cmake','-S',src,'-B',str(d),*flags],
                    ['cmake','--build',str(d),'--parallel','6','--verbose']]:
            print(*cmd, file=f, flush=True)
            sp.run(cmd, stdout=f, stderr=sp.STDOUT, check=True)
    for name, args in [('elf', ['readelf','-hW','-lW','-SW','-sW']), ('asm',['objdump','-d'])]:
        with (d/(name+'.txt')).open('w') as f:
            sp.run(['aarch64-linux-gnu-'+args[0], *args[1:], str(d/'miniEuler.elf')], stdout=f, check=True)
    info = (d/'elf.txt').read_text()
    assert 'AArch64' in info and re.search('Entry point address: +0x40200000',info)
    assert 'INTERP' not in info and (d/'miniEuler.map').stat().st_size
    with (d/'SHA256SUMS').open('w') as f:
        for name in ('miniEuler.elf','miniEuler.bin'):
            body = (d/name).read_bytes()
            assert body
            print(hashlib.sha256(body).hexdigest(), ' '+name, file=f)
    return verify(case, capture(d, case))


if __name__ == '__main__':
    os.environ['LC_ALL'] = 'C'
    with (out/'results.txt').open('w') as report:
        for case in sys.argv[1:] or cases:
            print('Running lab'+case, flush=True)
            result = run(case)
            line = f'PASS lab{case}  {result}'
            print(line, flush=True)
            print(line, file=report, flush=True)
