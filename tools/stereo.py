"""Report submitted stereo pairs, their source-frame budget and sustained runs."""
from pathlib import Path
import re
import argparse

pattern = re.compile(
    r"^(\d+)  Stereo delivery \| ([\d.]+) s \| ([\d.]+) pairs/s \| ([\d.]+) draws/s "
    r"\| total (\d+) \| clock ([012]) \| eye (\d+)% \| goal ([01])"
)


def measure(text):
    rows = []
    prev = None
    duration = 0
    for line in text.splitlines():
        if "-alpha loaded." in line and ("BattlefieldVR " in line or "WH3VR " in line):
            rows.clear()
            prev = None
        if any(token in line for token in ("Starting OpenXR", "Live stereo mode", "Full game overview", "Battle eye clock", "VR frames ")):
            prev = None
        m = pattern.search(line)
        if not m:
            continue
        tick, seconds, pairs, draws, total, clock, eye, goal = m.groups()
        tick, total, seconds, pairs, draws = int(tick), int(total), float(seconds), float(pairs), float(draws)
        if not prev or total < prev[1] or abs((tick-prev[0])/1000-seconds) > .2 or prev[2:] != (clock, eye):
            duration = 0
        prev = tick, total, clock, eye
        duration = (duration + seconds) if goal == "1" else 0
        rows.append((tick, clock, eye, seconds, pairs, draws, duration))
    return rows


def report(rows):
    if not rows:
        print("No full stereo delivery window in this launch yet.")
        return
    print("Tick       Clock    Eye     Seconds   Pairs/s   Frames/s   Run >=40")
    for t, c, e, s, p, f, run in rows[-15:]:
        name = {"0":"pose","1":"battle","2":"draw"}[c]
        print(f"{t:9}  {name:6} {e:>4}%    {s:6.2f}    {p:6.2f}     {f:6.2f}    {run:5.1f}s")
    for c,e in sorted({(r[1],r[2]) for r in rows}):
        values = [r for r in rows if r[1:3] == (c,e)]
        seconds = sum(r[3] for r in values)
        mean = sum(r[3]*r[4] for r in values)/seconds
        best = max(r[4] for r in values)
        sustained = max(r[6] for r in values)
        limited = sum(r[5] < 80 for r in values)
        name = {"0":"pose","1":"battle","2":"draw"}[c]
        print(f"Clock {c} ({name}), eye {e}%, {seconds:.1f}s, average {mean:.2f} pairs/s, best {best:.2f}, "
              f"longest >=40 run {sustained:.1f}s, below 80 source frames/s in {limited}/{len(values)} windows")
        for label, lo, hi in (("under 65",0,65),("65 to <80",65,80),("80 or more",80,float("inf"))):
            subset = [row for row in values if lo <= row[5] < hi]
            if not subset:
                continue
            t = sum(row[3] for row in subset)
            frames = sum(row[3]*row[5] for row in subset)
            actual = sum(row[3]*row[4] for row in subset)
            if t and frames:
                print(f"  {label} draws/s over {t:.1f}s | {actual/t:.2f} pairs/s | "
                      f"alternating ceiling {frames/(2*t):.2f} | {200*actual/frames:.1f}% paired")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    report(measure(parser.parse_args().log.read_text(encoding="utf-8",errors="replace")))
