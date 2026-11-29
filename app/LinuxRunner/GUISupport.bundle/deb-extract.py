#!/usr/bin/env python3
"""Unpack a Debian package's files (data.tar.*) where dpkg is not available.

    deb-extract.py PACKAGE.deb DESTINATION PREFIX

Only members under PREFIX (for example usr/lib/plexmediaserver) are written,
and none may leave DESTINATION. Used for Plex Media Server, which ships its
own libraries in that one directory. Standard library only."""
import io, os, sys, tarfile

def members(deb):
    with open(deb, 'rb') as f:
        if f.read(8) != b'!<arch>\n': sys.exit('DEB: not an ar archive')
        while True:
            header = f.read(60)
            if len(header) < 60: return
            name = header[:16].decode().strip().rstrip('/'); size = int(header[48:58].decode().strip())
            data = f.read(size); f.read(size % 2)
            yield name, data

def main():
    deb, dest, prefix = sys.argv[1], os.path.realpath(sys.argv[2]), sys.argv[3].strip('/') + '/'
    for name, data in members(deb):
        if not name.startswith('data.tar'): continue
        with tarfile.open(fileobj=io.BytesIO(data), mode='r:*') as archive:
            count = 0
            for m in archive:
                path = m.name.lstrip('./')
                if not (path + '/').startswith(prefix): continue
                target = os.path.realpath(os.path.join(dest, path))
                if not target.startswith(dest.rstrip('/') + '/'): continue
                if m.isdir(): os.makedirs(target, exist_ok=True); continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                if os.path.lexists(target): os.unlink(target)
                if m.issym(): os.symlink(m.linkname, target)
                elif m.isfile():
                    with archive.extractfile(m) as src, open(target, 'wb') as out: out.write(src.read())
                    os.chmod(target, m.mode & 0o7777); count += 1
            print('DEB: extracted', count, 'files'); return
    sys.exit('DEB: no data archive (zstd-compressed packages need dpkg)')

if __name__ == '__main__':
    main()
