#!/usr/bin/env python3
"""mcpb.py: packs tools/mcpb/ into gpu2.mcpb, the extension for Claude Desktop (docs/MCP.md). It is a plain zip; only needed after a change in tools/mcpb/.   python3 tools/mcpb.py"""
import json, os, zipfile
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); src = os.path.join(root, "tools", "mcpb"); out = os.path.join(root, "gpu2.mcpb")
json.load(open(os.path.join(src, "manifest.json"), encoding="utf-8"))
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for n in ("manifest.json", "readme.txt", "icon.png"):
        i = zipfile.ZipInfo(n, (2026, 12, 1, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16      # (the same bytes every time)
        z.writestr(i, open(os.path.join(src, n), "rb").read())
print(out, os.path.getsize(out), "bytes")
