from fetch import fetch
fetch('Warsaw', 'way["highway"~"^(motorway|trunk|primary|motorway_link|trunk_link|primary_link)$"](52.345,20.72,52.4,20.86);out geom;')
fetch('RailGaps', '(' + ''.join(('way["railway"="rail"](' + box + ');' for box in ['50.41,19.98,50.43,20.01', '50.48,20,50.49,20.03', '50.70,19.79,50.73,19.82', '52.20,20.91,52.22,20.94', '50.235,19.04,50.27,19.11', '50.33,18.60,50.35,18.64', '51.24,16.04,51.26,16.08', '51.19,16.14,51.24,16.2'])) + ');out geom;')
fetch('Kedzierzyn', 'way["railway"="rail"](50.31,18.12,50.40,18.27);out geom;')
