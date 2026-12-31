"""Gera o mapa-mundi do TOR ROUT a partir do Natural Earth 110m land (dominio publico).

Saidas:
  src/worldmap_data.h  - aneis de contorno (lon/lat *100) para desenhar com GDI+
  docs/mockup.html     - mockup HTML com o mapa embutido (template docs/mockup.src.html)
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEOJSON = os.path.join(ROOT, "scripts", "ne_110m_land.geojson")
HEADER = os.path.join(ROOT, "src", "worldmap_data.h")
TEMPLATE = os.path.join(ROOT, "docs", "mockup.src.html")
MOCKUP = os.path.join(ROOT, "docs", "mockup.html")

SVG_W, SVG_H = 1000.0, 500.0


def rings_from_geojson():
    with open(GEOJSON, encoding="utf-8") as fh:
        data = json.load(fh)
    rings = []
    for feat in data["features"]:
        geom = feat["geometry"]
        polys = geom["coordinates"] if geom["type"] == "MultiPolygon" else [geom["coordinates"]]
        for poly in polys:
            for ring in poly:
                if len(ring) < 4:
                    continue
                if max(p[1] for p in ring) < -60.0:  # omite Antartida
                    continue
                rings.append(ring)
    return rings


def svg_path(rings):
    parts = []
    for ring in rings:
        seg = []
        for i, (lon, lat) in enumerate(ring):
            x = (lon + 180.0) / 360.0 * SVG_W
            y = (90.0 - lat) / 180.0 * SVG_H
            seg.append(("M" if i == 0 else "L") + f"{x:.1f} {y:.1f}")
        parts.append("".join(seg) + "Z")
    return "".join(parts)


def write_header(rings):
    pts = []
    meta = []
    for ring in rings:
        start = len(pts)
        for lon, lat in ring:
            pts.append((int(round(lon * 100)), int(round(lat * 100))))
        meta.append((start, len(pts) - start))
    with open(HEADER, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("// Gerado por scripts/gen_worldmap.py a partir de Natural Earth 110m land (dominio publico).\n")
        fh.write("// Coordenadas: longitude/latitude * 100. Omitida a Antartida.\n")
        fh.write("#pragma once\n\n")
        fh.write("struct WorldRing { int first; int count; };\n\n")
        fh.write("static const short kWorldPts[][2] = {\n")
        for i in range(0, len(pts), 8):
            chunk = ", ".join("{%d,%d}" % p for p in pts[i:i + 8])
            fh.write("  " + chunk + ",\n")
        fh.write("};\n\n")
        fh.write("static const WorldRing kWorldRings[] = {\n")
        for i in range(0, len(meta), 8):
            chunk = ", ".join("{%d,%d}" % m for m in meta[i:i + 8])
            fh.write("  " + chunk + ",\n")
        fh.write("};\n\n")
        fh.write("static const int kWorldRingCount = %d;\n" % len(meta))
    return len(pts), len(meta)


def render_mockup(rings):
    if not os.path.exists(TEMPLATE):
        return False
    path = svg_path(rings)
    with open(TEMPLATE, encoding="utf-8") as fh:
        tpl = fh.read()
    html = tpl.replace("{{WORLD_PATHS}}", path)
    with open(MOCKUP, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(html)
    return True


def main():
    rings = rings_from_geojson()
    npts, nrings = write_header(rings)
    rendered = render_mockup(rings)
    print(f"aneis={nrings} pontos={npts} mockup={'sim' if rendered else 'template ausente'}")


if __name__ == "__main__":
    sys.exit(main())
