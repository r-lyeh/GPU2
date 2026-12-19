#!/usr/bin/env python3
# the comments that were typed into screenshots (PNG text chunk, keyword Comment), one line each.
#   python tools/comments.py [FOLDER or FILES..]        all of out/shots without arguments
#   python tools/comments.py --new [..]                 only those that docs/COMMENTS.md does not have yet
import glob, os, re, struct, sys
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def read(path):
    d = open(path, "rb").read(); i = 8; note = None; meta = ""
    while i + 12 <= len(d):
        n, t = struct.unpack(">I4s", d[i:i + 8]); b = d[i + 8:i + 8 + n]; i += 12 + n
        if t == b"iTXt" and b.startswith(b"Comment\0"): note = b.split(b"\0", 5)[-1].decode("utf-8", "replace")
        if t == b"tEXt" and b.startswith(b"Comment\0"): note = b[8:].decode("latin-1")
        if t == b"tEXt" and b.startswith(b"gpu2\0"): meta = b.decode("latin-1")
    at = re.search(r"nearest anchors: (\w+)", meta); return note, at.group(1) if at else "?"
if __name__ == "__main__":
    a = sys.argv[1:]; new = "--new" in a; a = [x for x in a if x != "--new"] or [os.path.join(HERE, "out", "shots")]; known = ""
    if new and os.path.exists(os.path.join(HERE, "docs", "COMMENTS.md")): known = open(os.path.join(HERE, "docs", "COMMENTS.md"), encoding="utf-8").read()
    for p in a:
        for f in sorted(glob.glob(os.path.join(p, "*.png"))) if os.path.isdir(p) else [p]:
            note, at = read(f); name = os.path.splitext(os.path.basename(f))[0]
            if note and name not in known: print(f"{name}  [{at}]  {note.strip()}")
