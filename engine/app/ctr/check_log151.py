"""Verify test151 counters and compare stable gameplay windows from OpenSK93.txt."""
from pathlib import Path
import re
from statistics import median
import sys


def report(path, mode):
    log = Path(path).read_text(errors="replace")
    total = re.search(r"CTR151 attempts (\d+) generated (\d+) guard (\d+) busy (\d+) nomem (\d+) "
                      r"real_ack (\d+) extra_ack (\d+) replaced (\d+)", log)
    if not total or "empty 0 IO errors 0" not in log:
        raise ValueError(f"{path}: incomplete run or gameplay errors")
    attempts, made, guard, busy, oom, real, extra, replaced = map(int, total.groups())
    if attempts != made + guard + busy + oom or extra > made or extra > real:
        raise ValueError(f"{path}: inconsistent FG counts")
    print(f"{path}: generated {made}/{attempts}, GSP real {real}, extra {extra}, "
          f"replacements {replaced}, guard {guard}, busy {busy}, memory skips {oom}")
    detail = re.search(r"CTR153 late (\d+) third (\d+) fast (\d+) cuts (\d+) "
                       r"gaps (\d+)/(\d+)/(\d+) replaced_extra (\d+)", log)
    if detail:
        late, third, fast, cuts, one, two, longer, lost = map(int, detail.groups())
        if fast + cuts != guard or late + third > made or lost > replaced:
            raise ValueError("inconsistent prediction scheduling counters")
        print(f"  slots released during draw {late}, third slot used {third}, "
              f"timing skips {fast}, motion skips {cuts}, replaced predictions {lost}")
        if one + two + longer:
            print(f"  GSP ACK spacing 1/2/3+ VBlanks {one}/{two}/{longer}, "
                  f"consecutive {100 * one / (one + two + longer):.1f}%")
    failures = re.findall(r"CTR93 settings save (?:open )?failed|save: write .*settings\.oss\.tmp failed", log)
    if failures:
        print(f"  WARNING: settings write failures {len(failures)}")
    if mode == "off" and (attempts or made or extra):
        raise ValueError("unexpected predictions in OFF run")
    if mode == "cart":
        switch = re.findall(r"CTR151 probe enabled ([01]) generated (\d+)", log)
        if ([s for s, _ in switch] != ["0", "1"] or switch[0][1] != switch[1][1]
                or not 0 < int(switch[0][1]) < made or not extra or oom
                or "CTR151 capture 1 columns" not in log):
            raise ValueError("missing prediction, capture or ON/OFF/ON transition")

    # Discard intervals spanning a logged toggle or opening. ACKs are
    # observations at VBlank; they cannot measure unique displayed images.
    windows = {0: [], 1: []}
    previous = current = None
    opening = False
    for line in log.splitlines():
        if "CTR123 opening " in line:
            opening = "opening start" in line
            previous = current = None
        if opening:
            continue
        if "CTR93 setting fg " in line or "CTR151 probe enabled" in line:
            previous = None
        fg = re.search(r"CTR151 window enabled (\d) generated (\d+) real_ack (\d+) extra_ack (\d+)", line)
        if fg:
            current = tuple(map(int, fg.groups()))
        fps = re.search(r"CTR140 cap \d fps ([\d.]+).* over40 (\d+)", line)
        if fps:
            enabled, count, ack, predicted = current or (0, 0, 0, 0)
            if previous == enabled and (not enabled or 95 <= ack <= 105) and (enabled or not count):
                windows[enabled].append((float(fps[1]), int(fps[2]), predicted))
            previous = enabled
            current = None
    for state, rows in windows.items():
        if rows:
            print(f"  FG {state}: {len(rows)} windows, median game FPS {median(r[0] for r in rows):.2f}, "
                  f"over 40 ms {sum(r[1] for r in rows)/len(rows):.1f}%, "
                  f"extra ACKs per 100 ticks {sum(r[2] for r in rows)/len(rows):.1f}")


if __name__ == "__main__":
    report(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "report")
