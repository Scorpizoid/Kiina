# make_release.py - packs a Kiina release into ..\release\:
#   Kiina-<version>-src.zip    the source
#   Kiina-<version>.zip        Kiina.sis + readme.txt + LICENSE, for users
# Kiina.sis itself is built on the VM (makesis, see readme.txt); copy it into
# release\ first, or only the source zip is made.  Only files git tracks go
# into the source zip, so dictionaries, fonts and study data never end up in it.
#
#   py tools/make_release.py [version]      (default 1.0)
#   py tools/make_release.py --list         only print what would go in

import os, subprocess, sys, zipfile

listonly = '--list' in sys.argv
args = [a for a in sys.argv[1:] if a != '--list']
version = args[0] if args else '1.0'
root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
out = os.path.join(root, 'release')
FILES = ['readme.txt', 'LICENSE']

tracked = subprocess.run(['git', 'ls-files'], cwd=root, capture_output=True,
                         text=True, check=True).stdout.split('\n')
members = [(os.path.join(root, a), a) for a in sorted(tracked) if a]

if listonly:
    for p, arc in members:
        print(arc, os.path.getsize(p))
    sys.exit(0)

# no release without the licence
for f in FILES:
    if not os.path.exists(os.path.join(root, f)):
        sys.exit('%s is missing: the release must carry it' % f)

name = 'Kiina-%s-src' % version
os.makedirs(out, exist_ok=True)
zpath = os.path.join(out, name + '.zip')
with zipfile.ZipFile(zpath, 'w', zipfile.ZIP_DEFLATED) as z:
    for p, arc in members:
        z.write(p, name + '/' + arc)
print('%s: %d files, %d KB' % (zpath, len(members), os.path.getsize(zpath) // 1024))

# makesis names it after the .pkg, in whatever case
sis = [f for f in os.listdir(out) if f.lower() == 'kiina.sis']
if not sis:
    print('No Kiina.sis in %s yet: build it on the VM, copy it there and run this again.' % out)
    sys.exit(1)
sis = os.path.join(out, sis[0])
bname = 'Kiina-%s' % version
bpath = os.path.join(out, bname + '.zip')
with zipfile.ZipFile(bpath, 'w', zipfile.ZIP_DEFLATED) as z:
    z.write(sis, bname + '/Kiina.sis')
    for f in FILES:
        z.write(os.path.join(root, f), bname + '/' + f)
print('%s: Kiina.sis (%d KB) + %s, %d KB' % (bpath, os.path.getsize(sis) // 1024, ', '.join(FILES), os.path.getsize(bpath) // 1024))
