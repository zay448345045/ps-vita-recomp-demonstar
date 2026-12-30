#!/usr/bin/env python3
"""Pack a staged build directory into a release asset.

Every artifact of this repository is produced inside a GitHub Actions runner and
uploaded straight to a GitHub Release; nothing is built or stored anywhere else.
This script is the single packaging path used by the workflow so all archives
carry the same layout, build metadata and checksums.

Usage:
    pack_release.py --platform linux-x64 --staging stage --out dist
    pack_release.py --platform windows-x64 --staging stage --out dist --format zip
"""
import argparse
import hashlib
import os
import platform
import subprocess
import sys
import tarfile
import time
import zipfile

IGNORE = {"__pycache__", ".git", ".gradle", "build", ".idea"}


def run(cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=60).stdout.strip().splitlines()[0]
    except Exception:
        return "unknown"


def walk(staging):
    for root, dirs, files in os.walk(staging):
        dirs[:] = sorted(d for d in dirs if d not in IGNORE)
        for f in sorted(files):
            yield os.path.join(root, f)


def build_info(platform_name, staging):
    lines = [
        "DemonStar unified build",
        "=======================",
        "",
        "artifact platform : %s" % platform_name,
        "built at (UTC)    : %s" % time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "runner os         : %s" % platform.platform(),
        "compiler (cc)     : %s" % run(["cc", "--version"]),
        "python            : %s" % sys.version.split()[0],
        "",
        "contents:",
    ]
    for p in walk(staging):
        lines.append("  %-52s %8d bytes" % (os.path.relpath(p, staging), os.path.getsize(p)))
    return "\n".join(lines) + "\n"


def sha256sums(staging):
    out = []
    for p in walk(staging):
        h = hashlib.sha256()
        with open(p, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h.update(chunk)
        out.append("%s  %s" % (h.hexdigest(), os.path.relpath(p, staging)))
    return "\n".join(out) + "\n"


def make_tar(src, dest):
    with tarfile.open(dest, "w:gz") as tf:
        for entry in sorted(os.listdir(src)):
            tf.add(os.path.join(src, entry), arcname=entry)


def make_zip(src, dest):
    with zipfile.ZipFile(dest, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for root, dirs, files in os.walk(src):
            dirs[:] = sorted(d for d in dirs if d not in IGNORE)
            for f in sorted(files):
                p = os.path.join(root, f)
                zf.write(p, os.path.relpath(p, src))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--platform", required=True, help="artifact platform tag, e.g. linux-x64")
    ap.add_argument("--staging", required=True, help="directory to package")
    ap.add_argument("--out", required=True, help="output directory")
    ap.add_argument("--format", default="tar.gz", choices=["tar.gz", "zip"])
    ap.add_argument("--name", default="demonstar-unified")
    args = ap.parse_args()

    staging = os.path.abspath(args.staging)
    if not os.path.isdir(staging):
        sys.exit("staging directory not found: %s" % staging)

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(staging, "BUILD-INFO.txt"), "w", encoding="utf-8") as f:
        f.write(build_info(args.platform, staging))
    with open(os.path.join(staging, "SHA256SUMS"), "w", encoding="utf-8") as f:
        f.write(sha256sums(staging))

    stem = "%s-%s" % (args.name, args.platform)
    if args.format == "zip":
        dest = os.path.join(args.out, stem + ".zip")
        make_zip(staging, dest)
    else:
        dest = os.path.join(args.out, stem + ".tar.gz")
        make_tar(staging, dest)

    print(os.path.abspath(dest))
    print("size: %d bytes" % os.path.getsize(dest))
    return 0


if __name__ == "__main__":
    sys.exit(main())
