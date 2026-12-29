#!/usr/bin/env python3
"""launchd_quiet.py IN OUT [--crimson-springboard]: a same-size copy of the iOS 18.7.8 root's launchd.plist with less background load.

Always disabled:
  linkd, siriactionsd              App Intents index, Shortcuts: kept the phone hot after every boot; Shortcuts and Siri suggestions stop working
  fairplayd.H2                     never starts here, but its callers waited for it forever: Notes and App Store stayed blank
  webbookmarksd                    the same for Safari's bookmarks
  spaceattributiond, wifip2pd      quit at once and were started again every 10 seconds; AirDrop's Wi-Fi link stays off
--crimson-springboard: SpringBoard is started through /usr/local/bin/sblaunch (tools/bergamotanet/sblaunch.c), which must be
installed first, together with Crimson; without it SpringBoard does not start.

The size does not change, so simg_putfile.py can put OUT into the root image. OUT is Apple's file: do not publish it.
"""
import plistlib
import sys

# job -> its key with the value true that is turned into Disabled
QUIET = {'/System/Library/LaunchDaemons/com.apple.%s.plist' % name: key for name, key in (
    ('linkd', 'EnablePressuredExit'), ('siriactionsd', 'EnablePressuredExit'), ('fairplayd.H2', 'KeepAlive'),
    ('WebBookmarks.webbookmarksd', 'EnablePressuredExit'), ('spaceattributiond', 'EnablePressuredExit'), ('wifip2pd', 'EnablePressuredExit'))}
SB_JOB = '/System/Library/LaunchDaemons/com.apple.SpringBoard.plist'
SB_OLD = b'/System/Library/CoreServices/SpringBoard.app/SpringBoard'
SB_NEW = b'/usr/local/bin' + b'sblaunch'.rjust(len(SB_OLD) - 14, b'/')     # padded with slashes to the same length


def patch(src, crimson=False):
    d = bytearray(src)
    assert d[:8] == b'bplist00', 'not a binary plist'
    osz, rsz = d[-26], d[-25]
    n, top, tab = (int.from_bytes(d[len(d) - k:len(d) - k + 8], 'big') for k in (24, 16, 8))
    off = lambda i: int.from_bytes(d[tab + i * osz:tab + (i + 1) * osz], 'big')
    ref = lambda p: int.from_bytes(d[p:p + rsz], 'big')

    def head(i):                                    # type, count, start of the payload
        p = off(i)
        t, c = d[p] >> 4, d[p] & 15
        p += 1
        if c == 15:
            k = 1 << (d[p] & 15)
            c = int.from_bytes(d[p + 1:p + 1 + k], 'big')
            p += 1 + k
        return t, c, p

    def text(i):
        t, c, p = head(i)
        return d[p:p + c].decode('ascii') if t == 5 else None

    def get(i, key):                                # position of the key reference, value object
        t, c, p = head(i)
        assert t == 13, 'not a dictionary'
        for j in range(c):
            if text(ref(p + j * rsz)) == key:
                return p + j * rsz, ref(p + (c + j) * rsz)
        raise KeyError(key)

    # the key reference is pointed at the existing string "Disabled"
    disabled = next(i for i in range(n) if text(i) == 'Disabled')
    jobs = get(top, 'LaunchDaemons')[1]
    for name, key in QUIET.items():
        pos, val = get(get(jobs, name)[1], key)
        assert d[off(val)] == 9, key + ' is not true'
        d[pos:pos + rsz] = disabled.to_bytes(rsz, 'big')
    out = bytes(d)
    if crimson:
        assert out.count(SB_OLD) == 1, 'SpringBoard path not found once'
        out = out.replace(SB_OLD, SB_NEW)

    # nothing else may differ
    a, b = plistlib.loads(src), plistlib.loads(out)
    for name, key in QUIET.items():
        assert a['LaunchDaemons'][name].pop(key) is True and 'Disabled' not in a['LaunchDaemons'][name]
        assert b['LaunchDaemons'][name].pop('Disabled') is True
    if crimson:
        a['LaunchDaemons'][SB_JOB]['ProgramArguments'] = [SB_NEW.decode()]
    assert a == b and len(src) == len(out)
    return out


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if a != '--crimson-springboard']
    if len(args) != 2:
        sys.exit(__doc__)
    with open(args[0], 'rb') as f:
        res = patch(f.read(), '--crimson-springboard' in sys.argv)
    with open(args[1], 'wb') as f:
        f.write(res)
    print('ok, same size:', len(res))
