"""Cross-check mapped inventory against independently prepared city totals."""
import json
from pathlib import Path
import sys


def read(path):
    return json.loads(Path(path).read_text())


stock = read(sys.argv[1] if len(sys.argv) > 1 else Path('src/survey.json'))
pilot = read('geography/stock.json')
towns = {t['teryt']: t for group in ('cities', 'rural') for t in read(f'settlements/{group}.json')}
total = [0] * 5
pilot_count = pilot_area = 0
print("TERYT buildings dwellings capacity population floors")
for code, rows in stock.items():
    count = dwellings = capacity = floors = area = 0
    for level, style, n, footprint, *units in rows:
        assert len(units) == 4 and min(units) >= 0 and sum(units) >= n > 0
        assert footprint > 0 and 0 <= style < 6
        count += n
        dwellings += sum(units)
        capacity += sum(i * j for i, j in zip(units, (1, 2, 3, 5)))
        floors += (level or 2) * n
        area += (level or 2) * footprint
    values = [count, dwellings, capacity, towns[code]['pop'], floors]
    print(code, *values)
    total = [x + y for x, y in zip(total, values)]
    if code[:4] in pilot:
        baseline = pilot[code[:4]]
        pilot_count += count
        pilot_area += area
        # Simplified PRG moves one footprint between Gdańsk and Gdynia.
        delta = count - baseline['residential']
        assert delta == {'2261011': -1, '2262011': 1}.get(code, 0)
        assert abs(area - baseline['resArea'] - delta * 306.55) < 2
assert pilot_count == sum(row['residential'] for row in pilot.values())
assert abs(pilot_area - sum(row['resArea'] for row in pilot.values())) < 8
assert sum(row[2] for code in stock if code.startswith('1814') for row in stock[code]) == 22140
assert set(stock) == set(towns)
assert (total[0],total[3]) == (7946807,37242958)
print("total", *total)
