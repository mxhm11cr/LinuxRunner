#!/usr/bin/env python3
"""Extract files from a public container image (anonymous registry pull).

    oci-fetch.py ghcr.io advplyr/audiobookshelf 2.38.0 arm64 /app/ DEST [--exclude PREFIX ...]

Used by Modes for components whose official builds are published only as
container images (Audiobookshelf's prebuilt web client). Only files under the
given path are written; layers are applied in order, whiteouts honoured, and
no path may escape DEST. Standard library only."""
import io, json, os, sys, tarfile, urllib.request

def get(url, token=None, accept=None):
    request = urllib.request.Request(url, headers={'User-Agent': 'LinuxRunner-Modes'})
    if token: request.add_header('Authorization', 'Bearer ' + token)
    if accept: request.add_header('Accept', accept)
    return urllib.request.urlopen(request, timeout=120)

def main():
    args = sys.argv[1:]
    excludes = []
    while '--exclude' in args:
        i = args.index('--exclude'); excludes.append(args[i + 1].strip('/') + '/'); del args[i:i + 2]
    registry, repo, tag, arch, prefix, dest = args
    prefix = prefix.strip('/') + '/'
    token = json.load(get(f'https://{registry}/token?scope=repository:{repo}:pull'))['token']
    index_types = 'application/vnd.oci.image.index.v1+json,application/vnd.docker.distribution.manifest.list.v2+json'
    manifest_types = 'application/vnd.oci.image.manifest.v1+json,application/vnd.docker.distribution.manifest.v2+json'
    top = json.load(get(f'https://{registry}/v2/{repo}/manifests/{tag}', token, index_types + ',' + manifest_types))
    if 'manifests' in top:
        match = [m for m in top['manifests'] if m.get('platform', {}).get('os') == 'linux' and m['platform'].get('architecture') == arch]
        if not match: sys.exit(f'OCI: no linux/{arch} image for {repo}:{tag}')
        top = json.load(get(f'https://{registry}/v2/{repo}/manifests/{match[0]["digest"]}', token, manifest_types))
    root = os.path.realpath(dest); os.makedirs(root, exist_ok=True)
    written = 0
    for number, layer in enumerate(top['layers'], 1):
        print(f'OCI: layer {number}/{len(top["layers"])} ({layer["size"] // 1048576} MB)', flush=True)
        blob = get(f'https://{registry}/v2/{repo}/blobs/{layer["digest"]}', token)
        with tarfile.open(fileobj=blob, mode='r|*') as archive:
            for member in archive:
                name = member.name.lstrip('./')
                if not name.startswith(prefix): continue
                rel = name[len(prefix):]
                if not rel or any(rel.startswith(e) or rel + '/' == e for e in excludes): continue
                base = os.path.basename(rel)
                target = os.path.realpath(os.path.join(root, rel))
                if not (target == root or target.startswith(root + os.sep)): continue
                if base.startswith('.wh.'):
                    victim = os.path.join(os.path.dirname(target), base[4:])
                    if os.path.isdir(victim) and not os.path.islink(victim):
                        import shutil; shutil.rmtree(victim, ignore_errors=True)
                    elif os.path.lexists(victim): os.unlink(victim)
                    continue
                if member.isdir(): os.makedirs(target, exist_ok=True); continue
                os.makedirs(os.path.dirname(target), exist_ok=True)
                if os.path.lexists(target) and not os.path.isdir(target): os.unlink(target)
                if member.issym(): os.symlink(member.linkname, target)
                elif member.isfile():
                    with archive.extractfile(member) as source, open(target, 'wb') as out:
                        while chunk := source.read(1 << 20): out.write(chunk)
                    os.chmod(target, member.mode & 0o755 | 0o644); written += 1
    if not written: sys.exit(f'OCI: nothing under /{prefix} in {repo}:{tag}')
    print(f'OCI: extracted {written} files', flush=True)

if __name__ == '__main__':
    main()
