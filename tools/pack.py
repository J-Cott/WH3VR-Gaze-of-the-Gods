"""Build a WH3 PFH5 auto-loaded pack. No launcher config is changed."""
import struct
from pathlib import Path

def pack(entries):
    idx = b"".join(struct.pack("<IB", len(src), 0) + path + b"\0" for path, src in entries)
    # PFH5 type 4 ("movie") is mounted at startup, including local non-Workshop packs.
    return struct.pack("<4s6I", b"PFH5", 4, 0, 0, len(entries), len(idx), 0) + idx + b"".join(src for _, src in entries)

if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    (root / "build").mkdir(exist_ok=True)
    entries = [
        (b"script\\battle\\mod\\battlefield_vr.lua", (root / "mod/battlefield_vr.lua").read_bytes()),
        (b"script\\battle\\mod\\battlefield_vr_unit.lua", (root / "mod/battlefield_vr_unit.lua").read_bytes()),
        (b"script\\campaign\\mod\\battlefield_vr_campaign.lua", (root / "mod/battlefield_vr_campaign.lua").read_bytes()),
        (b"script\\frontend\\mod\\battlefield_vr_frontend.lua", (root / "mod/battlefield_vr_frontend.lua").read_bytes()),
    ]
    (root / "build/BattlefieldVR.pack").write_bytes(pack(entries))
