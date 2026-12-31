"""check-app.py App.app: refuse what this phone cannot run or sideload.sh does not handle; print NAME, ID, EXE, then one Mach-O path per line."""
import sys,os,re,struct,plistlib
app=sys.argv[1].rstrip('/'); name=os.path.basename(app)
def no(s): print('REFUSED:',s,file=sys.stderr); sys.exit(1)
def slices(b):
    if b[:4] in (b'\xca\xfe\xba\xbe',b'\xca\xfe\xba\xbf'):
        w=b[3]==0xbf
        for i in range(struct.unpack_from('>I',b,4)[0]):
            yield struct.unpack_from('>Q' if w else '>I',b,8+(32 if w else 20)*i+8)[0]
    else: yield 0
def macho(p):
    b=open(p,'rb').read()
    if b[:4] not in (b'\xcf\xfa\xed\xfe',b'\xca\xfe\xba\xbe',b'\xca\xfe\xba\xbf'): return False
    r=p[len(app)+1:]; ok=False
    for o in slices(b):
        if b[o:o+4]!=b'\xcf\xfa\xed\xfe' or struct.unpack_from('<I',b,o+4)[0]!=0x100000c: continue
        ok=True; q=o+32
        for _ in range(struct.unpack_from('<I',b,o+16)[0]):
            c,n=struct.unpack_from('<II',b,q)
            if c==0x2c and struct.unpack_from('<I',b,q+16)[0]: no(f'{r} is encrypted by FairPlay (an App Store download); out of scope')
            if c==0x32 and struct.unpack_from('<I',b,q+8)[0]!=2: no(f'{r} is not for iPhone (platform {struct.unpack_from("<I",b,q+8)[0]}; 7 = simulator)')
            q+=n
    if not ok: no(f'{r} has no arm64 code')
    return True
try: i=plistlib.load(open(app+'/Info.plist','rb'))
except Exception as e: no(f'Info.plist: {e}')
ident,exe=str(i.get('CFBundleIdentifier','')),str(i.get('CFBundleExecutable',''))
if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]*\.app',name): no(f'folder name "{name}": use letters, digits, dots, - and _ only')
if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9.-]+',ident): no(f'bundle ID "{ident}"')
if re.match(r'com\.(apple|bergamota)\.',ident,re.I): no(f'bundle ID {ident} belongs to the system')
if not re.fullmatch(r'[A-Za-z0-9._-]+',exe) or not os.path.isfile(f'{app}/{exe}'): no(f'main program "{exe}"')
if tuple(int(x) for x in str(i.get('MinimumOSVersion','0')).split('.'))>(18,7,8): no(f'needs iOS {i["MinimumOSVersion"]}; this phone has 18.7.8')
out=[]
for d,ds,fs in os.walk(app):
    for f in ds+fs:
        p=os.path.join(d,f)
        if os.path.islink(p) or not (os.path.isdir(p) or os.path.isfile(p)): no(f'link or special file: {p[len(app)+1:]}')
        if re.search(r'[\x00-\x1f\\]',f) or f!=f.strip(): no(f'odd file name: {f!r}')
        if f.endswith(('.appex','.app')): no(f'{f}: extensions and apps inside an app are not supported yet')
    out+=[p for p in (os.path.join(d,f) for f in fs) if macho(p)]
if f'{app}/{exe}' not in out: no(f'{exe} is not Mach-O')
print(name,ident,exe,*out,sep='\n')
