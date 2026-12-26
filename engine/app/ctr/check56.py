"""Check the OpenSK56 Azahar log: require the five 'CTR56 play' stage lines and no IO errors >0."""
import os
import re
from pathlib import Path

sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
log = sd / 'OpenSK56.txt'

text = log.read_text(encoding='utf-8', errors='replace')
assert text.strip(), f'{log}: empty log'

for stage in ('move', 'talk', 'enter', 'exit', 'end'):
    needle = f'CTR56 play {stage}'
    assert needle in text, f'{log}: missing {needle!r}'
    print(f'{needle}: present')

counts = [int(n) for n in re.findall(r'IO errors (\d+)', text)]
assert counts, f'{log}: no IO errors report found'
bad = [n for n in counts if n > 0]
assert not bad, f'{log}: IO errors >0 reported: {bad}'
print(f'IO errors: {len(counts)} report(s), all 0')

print('OK: all five CTR56 play lines present, no IO errors >0')
