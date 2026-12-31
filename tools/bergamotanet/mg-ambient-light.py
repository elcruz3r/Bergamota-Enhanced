"""mg-ambient-light.py lihat FILE | ubah IN OUT true|false | --uji (show | change | self-test): MobileGestalt's cached answer to "ambient-light-sensor". Prints nothing else of the file.
libMobileGestalt 18.7.8: 160-byte records, at +0 the key (lo3szoQ4sLy7o3+ZD0GcAQ), +8 the function, +154 the slot (27), +156 the type (11 = yes/no). A yes/no answer is one byte at CacheData[8 * slot], and
CacheData[5264 + slot] = 1 says it was computed (read +0x1980, stored +0x3cf8, written to the file +0x46df0). CacheExtra never holds this type.
The file is com.apple.MobileGestalt.plist in the phone's MobileGestalt cache; it holds data of your phone: do not publish it. Without a "yes" here Settings hides Auto-Brightness."""
import plistlib, sys
N, SLOT = 658, 27; V, S = 8 * SLOT, 8 * N + SLOT
def baca(b):
    p = plistlib.loads(b); d = p['CacheData']; assert len(d) == 9 * N and p['CacheVersion'] == '22H352', 'not the cache of iOS 18.7.8'
    assert d[V] in (0, 1) and not any(d[V+1:V+8]) and all(x in (0, 1) for x in d[8*N:]), 'unexpected layout'; return p, d
def ubah(b, v): p, d = baca(b); d = bytearray(d); d[V] = v; d[S] = 1; p['CacheData'] = bytes(d); return plistlib.dumps(p, fmt=plistlib.FMT_BINARY, sort_keys=False)
if __name__ == '__main__':
    if sys.argv[1] == 'lihat': d = baca(open(sys.argv[2], 'rb').read())[1]; print('not computed yet' if not d[S] else 'yes' if d[V] else 'no')
    elif sys.argv[1] == 'ubah':
        a = open(sys.argv[2], 'rb').read(); b = ubah(a, sys.argv[4] == 'true'); p, q = plistlib.loads(a), plistlib.loads(b); x, y = p.pop('CacheData'), q.pop('CacheData')
        assert p == q and {i for i in range(9 * N) if x[i] != y[i]} <= {V, S}, 'something else changed'; open(sys.argv[3], 'wb').write(b)
    else:
        def f(v=0, s=1, l=9*N, ver='22H352', sisa=0): d = bytearray(l); d[V:V+2] = bytes([v, sisa]); d[8*N:] = bytes(max(0, l - 8*N)); d[S:S+1] = bytes([s]); return plistlib.dumps({'CacheData': bytes(d), 'CacheVersion': ver, 'CacheExtra': {'n': 3}}, fmt=plistlib.FMT_BINARY)
        assert plistlib.loads(ubah(ubah(f(), True), False)) == plistlib.loads(f()) and baca(ubah(f(s=0), True))[1][S] == 1 and baca(ubah(f(), True))[1][V] == 1
        for x in (f(l=300), f(ver='22H400'), f(v=7), f(sisa=9), f()[:50]):
            try: baca(x)
            except Exception: continue
            raise SystemExit('a foreign file was accepted')
        print('ok')
