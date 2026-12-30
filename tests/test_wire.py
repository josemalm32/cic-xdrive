"""A simulated car on the MOIP port: what the plugin sends must arrive, byte by byte."""
import socket, subprocess, sys, threading

seen = []
state = {'f': 1, 'b': 0}


def frame(c):
    b = b''
    while len(b) < 2 or len(b) < (b[0] << 8 | b[1]):
        x = c.recv((2 if len(b) < 2 else b[0] << 8 | b[1]) - len(b))
        if not x: raise OSError
        b += x
    return b


def answer(kind, ecu, q):
    h = q.hex()
    if ecu not in (0x19, 0x29): return None
    if h == '1a80':
        if kind == 'f': return b'\x7f\x1a\x11'
        diag = 0x1230 if ecu == 0x19 and kind == 'b' else 0xbca
        return b'\x5a\x80' + bytes(8) + diag.to_bytes(2, 'big') + bytes(2)
    if h == '22f150': return bytes.fromhex('62f1500f1060')
    if h.startswith('2edbe1'): state['f'] = q[3]; return b'\x6e\xdb\xe1'
    if h == '22dbe1': return b'\x62\xdb\xe1' + bytes([state['f']])
    if h.startswith('3120'): return b'\x71\x20' + q[2:3]
    if h.startswith('2ef016'): state['b'] = q[3]; return b'\x6e\xf0\x16'
    if h == '224012': return bytes.fromhex('62401201ff014e104e20' if state['b'] else '62401200ff004e204e20')
    return bytes([0x7f, q[0], 0x11])


def serve(c, kind):
    try:
        frame(c); frame(c)
        reg = b''.join(bytes([0, 0, 6, i]) for i in (0x10, 0x36, 0xf0, 0xf2, 0xf7, 0xfa))
        c.sendall(bytes([0, 8, 6, 0xdb, 0, 1, 0, 2, 0, 4, 3, 4, 0, 12 + len(reg), 2, 0xdb, 0, 0, 2, 0, 10, 1, 12, 0]) + reg)
        tester = frame(c)[6]
        while True:
            r = frame(c)
            ecu, q = r[13], r[14:]
            seen.append('%02x:%s' % (ecu, q.hex()))
            a = answer(kind, 0x29 if ecu in (0xef, 0xdf, 0x40, 0x12) else ecu, q)
            if a: c.sendall(bytes([0, 14 + len(a), 2, 0xdb, 0, 0, 6, tester, 0, 0x50, 0x0c, 0, ecu if ecu < 0xd0 else 0x29, tester]) + a)
    except OSError:
        pass


def writes():
    return [x for x in seen if x[3:5] not in ('1a', '22', '19', '18', '21', '17', '3e')]


def run(kind, want):
    del seen[:]
    p = subprocess.run([sys.argv[1], kind, want], capture_output=True, text=True, timeout=60)
    return p.returncode, p.stdout


srv = socket.socket()
srv.bind(('127.0.0.1', 10200))
srv.listen(8)
current = 'f'


def accept():
    while True:
        c, _ = srv.accept()
        c.settimeout(60)
        threading.Thread(target=serve, args=(c, current), daemon=True).start()


threading.Thread(target=accept, daemon=True).start()
for current, want, expected in (('f', '0', '29:2edbe100'), ('f', '1', '29:2edbe101'), ('d', '0', '29:312001'), ('d', '1', '29:312000'),
                                ('b', '0', '19:2ef01601ff014e10'), ('b', '1', '19:2ef01600ff004e20')):
    rc, out = run(current, want)
    assert rc == 0 and writes() == [expected], (current, want, rc, seen, out)
current = 'f'
rc, out = run('x', '0')
assert rc == 0 and 'refused' in out and not writes(), (rc, seen, out)
print('test_wire OK')
