#!/usr/bin/env python3
"""Build a single-file offline voice instrument. Does not download anything."""
import argparse
import base64
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--zig", default="zig")
p.add_argument("--out", type=Path, default=root / "KANTTS-Instrument.html")
p.add_argument("--wasm", type=Path, help="optional raw WASM output for integration")
a = p.parse_args()
with tempfile.TemporaryDirectory() as tmp:
    wasm = Path(tmp) / "voice.wasm"
    names = ("voice_text", "voice_phones", "voice_pcm", "voice_patch", "voice_tokenize", "voice_render")
    subprocess.run([a.zig, "cc", "-target", "wasm32-wasi", "-mexec-model=reactor",
                    "-O2", "-ffp-contract=off", "-std=c99", "-Iengine",
                    '-DKT_WEIGHTS="kt_weights.h"', "-Wl,--export-memory",
                    *["-Wl,--export=" + name for name in names],
                    "instrument/bridge.c", "engine/kt.c", "engine/g2p.c", "-o", str(wasm)],
                   check=True, cwd=root)
    data = wasm.read_bytes()
    if a.wasm:
        a.wasm.write_bytes(data)
    html = (root / "instrument/index.html").read_text().replace("%%VOICE_WASM%%", base64.b64encode(data).decode())
    from html import escape
    notices = "\n\n".join((root / name).read_text() for name in ("LICENSE", "NOTICE", "CMUDICT-LICENSE"))
    html = html.replace("%%VOICE_NOTICES%%", escape(notices))
    a.out.write_text(html)
    print(f"{a.out}: {len(data):,} WASM bytes, {a.out.stat().st_size:,} standalone HTML bytes")
