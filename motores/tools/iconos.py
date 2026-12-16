#!/usr/bin/env python3
"""Los íconos de los motores: una fuente (iconos.txt, 16×16 en 1 bit) y dos salidas, así el aparato y la Estación
dibujan los mismos píxeles.
  motores/src/fg_iconos.h  const uint16_t FG_ICON[n][16] en flash (32 B por ícono; bit 15 = columna 0)
  estacion/js/iconos.js    {NOMBRE: 'd del path'} para un <svg viewBox="0 0 16 16"> con crispEdges
Uso: python3 motores/tools/iconos.py [--hoja salida.png]"""
import re, sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ = AQUI.parent.parent


def leer(p):
    icons, cur = [], None
    for ln in p.read_text().splitlines():
        m = re.match(r'^= (\w+) · (.+)$', ln)
        if m:
            cur = {'k': m.group(1), 'n': m.group(2), 'rows': []}
            icons.append(cur)
        elif cur is not None and ln and set(ln) <= set('#.') and len(ln) == 16:
            cur['rows'].append(ln)
    for ic in icons:
        if len(ic['rows']) != 16:
            sys.exit(f'{ic["n"]}: {len(ic["rows"])} renglones (van 16)')
    return icons


def svg_d(rows):
    d = []
    for y, r in enumerate(rows):
        x = 0
        while x < 16:
            if r[x] == '#':
                x0 = x
                while x < 16 and r[x] == '#':
                    x += 1
                d.append(f'M{x0} {y}h{x - x0}v1h-{x - x0}z')
            else:
                x += 1
    return ''.join(d)


def main():
    icons = leer(AQUI / 'iconos.txt')
    c = ['/* generado por motores/tools/iconos.py desde iconos.txt: no editar. 16×16 en 1 bit (bit 15 = columna 0),',
         f' * en flash: {32 * len(icons)} B. El índice es el número del motor (E_* de fg_box.c). */',
         '#pragma once', '#include <stdint.h>', f'#define FG_NICON {len(icons)}',
         'static const uint16_t FG_ICON[FG_NICON][16] = {']
    for ic in icons:
        w = [int(r.replace('#', '1').replace('.', '0'), 2) for r in ic['rows']]
        c.append('    {' + ', '.join(f'0x{v:04X}' for v in w) + '},   /* ' + ic['n'] + ' */')
    c.append('};')
    (RAIZ / 'motores/src/fg_iconos.h').write_text('\n'.join(c) + '\n')
    js = ['// Generado por motores/tools/iconos.py desde motores/tools/iconos.txt: no editar. Los mismos píxeles que el aparato.',
          '// Cada valor es el d de un <path> en viewBox 0 0 16 16; se dibuja con shape-rendering crispEdges a 16, 32 o 48 px.',
          'export default {']
    for ic in icons:
        js.append(f"  '{ic['n']}': '{svg_d(ic['rows'])}',")
    js.append('};')
    (RAIZ / 'estacion/js/iconos.js').write_text('\n'.join(js) + '\n')
    if '--hoja' in sys.argv:
        from PIL import Image, ImageDraw
        out = sys.argv[sys.argv.index('--hoja') + 1]
        cols, cw, ch = 6, 150, 110
        im = Image.new('RGB', (cols * cw + 20, (len(icons) + cols - 1) // cols * ch + 20), (11, 11, 10))
        dr = ImageDraw.Draw(im)
        for i, ic in enumerate(icons):
            ox, oy = 10 + (i % cols) * cw, 10 + (i // cols) * ch
            for y, r in enumerate(ic['rows']):
                for x, v in enumerate(r):
                    if v == '#':
                        dr.rectangle([ox + x * 5, oy + y * 5, ox + x * 5 + 4, oy + y * 5 + 4], fill=(242, 238, 228))
            dr.text((ox, oy + 84), ic['n'], fill=(150, 146, 138))
        im.save(out)
    print(len(icons), 'íconos')


main()
