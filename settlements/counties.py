"""County selection shared between fetch and export."""
def select(extra):
    codes = ['1261','2262','1465','0264','1061','3064','2261','2469','1863','2264']
    for county in extra:
        if len(county)!=4 or not county.isdecimal():
            raise ValueError(f'Expected a four-digit powiat TERYT code, got {county}')
        if county not in codes:
            codes.append(county)
    return {c:'warsaw.zip' if c=='1465' else c+'.zip' for c in codes}
