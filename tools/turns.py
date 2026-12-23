"""Summarise measured camera turns in the last WH3VR launch."""
import argparse
import re
from pathlib import Path


def windows(lines):
    motion = scene = None
    turn_since = None
    for line in lines:
        if ("BattlefieldVR " in line or "WH3VR " in line) and "-alpha loaded." in line:
            motion = scene = None
            turn_since = None
        elif "  Stopped |" in line or "  VR frames " in line:
            turn_since = None
        elif "  Seated turn " in line:
            turn = re.search(r"^(\d+)  Seated turn (-?\d+)", line)
            turn_since = int(turn[1]) if turn and turn[2] != "0" else None
        elif "  Motion " in line:
            motion = re.search(r"Motion ([\d.]+)s \| XR ([\d.]+)/s .*?Lua ([\d.]+)/s .*?game turns ([\d.]+)/s \| peak ([\d.]+) ms .*?HUD (\d+)", line)
            scene = None
        elif "  Scene |" in line:
            scene = re.search(r"matrix (-?\d+) \| fresh (\d+)/(\d+) \| measured (\d+) \| rendered turns (\d+) \(([\d.]+)/s\) \| blend (\d+)", line)
        elif "  Frame budget " in line and motion and scene:
            gaps = re.search(r"gaps over 25 ms (\d+)/(\d+)", line)
            if gaps:
                sec, xr, lua, observed, peak, hud = motion.groups()
                layout, fresh, frames, samples, turns, rate, blend = scene.groups()
                if frames == gaps[2] and int(frames) > 0:
                    complete = float(sec) >= 5 and hud == '0' and layout != '0' and fresh == frames == samples == turns
                    tick = line.split()[0]
                    # Leave margin for the delayed readback and timestamp rounding.
                    steady = turn_since is not None and int(tick)-turn_since > 1000*float(sec)+150
                    yield (tick, sec, xr, lua, observed, rate, f"{turns}/{frames}", fresh,
                           samples, layout, blend, peak, gaps[1], "yes" if steady else "-", "yes" if complete else "-")
            motion = scene = None


def latest(text):
    start = max(text.rfind("  BattlefieldVR "), text.rfind("  WH3VR "))
    return text[start:] if start >= 0 else text


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="Path to BattlefieldVR/session.log")
    args = parser.parse_args()
    rows = list(windows(latest(args.log.read_text(encoding="utf-8", errors="replace")).splitlines()))
    if rows:
        print("Tick  Seconds XR/s Lua/s LuaTurns/s Scene/s Turns/XR Fresh Measured Layout Blend_ms Peak_ms Gaps_25ms HeldTurn AllFrames")
        for row in rows:
            print("  ".join(row))
        print("Only compare full windows inside a sustained turn. Equal counts do not establish smooth frame pacing.")
    else:
        print("No complete camera diagnostics in the latest launch.")
