"""Create the two GitHub assets and their checksums from an explicit set of paths."""
from pathlib import Path
import hashlib
import struct
import zipfile

root = Path(__file__).resolve().parents[1]
out = root / "dist"
setup = out / "WH3VR-Gaze-of-the-Gods-Setup.exe"
notices = root / "build/THIRD-PARTY.txt"
mod = (root / "build/BattlefieldVR.pack").read_bytes()
magic, flags, deps, dep_bytes, n, index, stamp = struct.unpack_from("<4s6I", mod)
assert (magic, flags, deps, dep_bytes, n, stamp) == (b"PFH5", 4, 0, 0, 4, 0)
cursor, payload = 28, 28+index
for folder, name in [("battle", "battlefield_vr.lua"), ("battle", "battlefield_vr_unit.lua"), ("campaign", "battlefield_vr_campaign.lua"), ("frontend", "battlefield_vr_frontend.lua")]:
    size, compressed = struct.unpack_from("<IB", mod, cursor)
    end = mod.index(0, cursor+5)
    assert not compressed and mod[cursor+5:end].decode() == f"script\\{folder}\\mod\\{name}"
    assert mod[payload:payload+size] == (root / "mod" / name).read_bytes()
    cursor, payload = end+1, payload+size
assert cursor == 28+index and payload == len(mod)
print("PASS  PFH5 automatic loading flag, paths, sizes, battle, campaign and frontend scripts")
release = out / "WH3VR-Gaze-of-the-Gods-0.47.1-alpha-win64.zip"
sources = out / "WH3VR-Gaze-of-the-Gods-source.zip"
with zipfile.ZipFile(release, "w", compression=zipfile.ZIP_DEFLATED) as z:
    for f in [setup, root/"README.md", root/"GUIDE.md", root/"CHANGELOG.md", root/"PLAYTEST.md", root/"ROADMAP.md", root/"VR-clarity.md", notices]:
        z.write(f, f.name)
with zipfile.ZipFile(sources, "w", compression=zipfile.ZIP_DEFLATED) as z:
    for pattern in [".gitignore", ".github/ISSUE_TEMPLATE/*.md", "ROADMAP.md", "PLAYTEST.md", "README.md", "GUIDE.md", "CHANGELOG.md", "VR-clarity.md", "docs/*.png", "build.ps1", "update.ps1", "update.cmd",
                    "tools/*.py", "tools/*.ps1", "src/*.h", "src/*.cpp", "src/*.hlsl",
                    "installer/*.cs", "installer/*.txt", "mod/*.ini", "mod/*.lua", "tests/*.lua", "tests/*.cpp", "tests/*.h", "tests/*.cs"]:
        files = sorted(root.glob(pattern))
        if not files:
            raise FileNotFoundError(pattern)
        for f in files:
            z.write(f, "WH3VR-Gaze-of-the-Gods/" + f.relative_to(root).as_posix())
for archive in (release, sources):
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
with (out / "SHA256SUMS.txt").open("w", encoding="ascii", newline="\n") as hashes:
    for f in [setup, release, sources]:
        hashes.write(hashlib.sha256(f.read_bytes()).hexdigest() + "  " + f.name + "\n")
print("PASS  release and source archives")
