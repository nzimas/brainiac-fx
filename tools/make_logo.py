#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""BRAINIAC FX's logo, after BRAINIAC's: the same brain, drawn with one line that is a patch cable. BRAINIAC makes sound, so
its cable has one plug. This one has two: sound goes in on the left, through smooth folds, and comes out on the right,
through teeth. FX stands in a filled box, as the effects do on the module's screen. No font.
  make_logo.py      writes assets/logo/*.svg and the website's copies"""
import math, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
MINT, AMBER = '#8dffc0', '#ffc53d'              # mint: the colour BRAINIAC's cable ends in
CX, CY, RX, RY, GAP = 50, 41, 43, 36, 5.2

def rows(n): return [CY - RY + RY * (i + .5) / n for i in range(2 * n)]
def edge(side, y): return CX + side * RX * math.sqrt(max(0, 1 - ((y - CY) / (RY + 3)) ** 2))
def curves(n):
    ys = rows(n); r = (ys[1] - ys[0]) / 2; inn = CX - GAP; d = ['M50 %.2f H%.2f' % (ys[0], inn)]
    for i in range(2 * n - 1):
        out = i % 2 == 0; x = max(edge(-1, ys[i]), edge(-1, ys[i + 1])) + r if out else inn - r
        d.append('H%.2f A%.2f %.2f 0 0 %d %.2f %.2f' % (x, r, r, 0 if out else 1, x, ys[i + 1]))
    return ' '.join(d), ys[-1]
def teeth(n):
    ys = rows(n); d = ['M50 %.2f H%.2f' % (ys[0], CX + GAP)]
    for i in range(1, 2 * n): d.append('L%.2f %.2f' % ((edge(1, ys[i]) - 6, ys[i]) if i % 2 else (CX + GAP + 2, ys[i])))
    return ' '.join(d), ys[-1]
def emblem(a, b, w=4.6, n=5, apart=11):
    l, low = curves(n); r, last = teeth(n); inn = CX - GAP; tip = edge(1, last) - 1
    plug = lambda x, c: '<path fill="%s" d="M%.2f 85 h9 v6 h-2.4 v7 h-4.2 v-7 h-2.4 z"/>' % (c, x - 4.5)
    return ('<g fill="none" stroke-width="%.1f" stroke-linejoin="miter" stroke-miterlimit="8">'
            '<path stroke="%s" d="%s H%.2f A3 3 0 0 1 %.2f %.2f V86"/><path stroke="%s" d="%s L%.2f %.2f V86"/></g>%s%s'
            % (w, a, l, CX - apart - 3, CX - apart, low + 3, b, r, CX + apart, last + 5.5, plug(CX - apart, a), plug(CX + apart, b)))
LETTERS = {   # BRAINIAC's own, on a field 100 high; the stroke's middle. F and X are new
    'B': (62, 'M8 50 H36 A21 21 0 0 0 36 8 H8 V92 H38 A21 21 0 0 0 38 50'),
    'R': (62, 'M8 100 V8 H34 A22 22 0 0 1 34 52 H8 M32 52 C46 54 54 66 54 82 V100'),
    'A': (66, 'M8 100 V33 A25 25 0 0 1 58 33 V100 M8 64 H58'), 'I': (16, 'M8 0 V100'),
    'N': (66, 'M8 100 V8 H20 L46 92 H58 V0'), 'a': (66, 'M8 100 V8 H58 V100 M8 60 H58'), 'C': (60, 'M60 8 H8 V92 H60'),
    'F': (54, 'M8 100 V8 H54 M8 52 H48'), 'X': (64, 'M6 0 L58 100 M58 0 L6 100')}
def word(a, b, x, y, s, gap=22):
    out = ''
    for i, c in enumerate('BRAINIaC'):
        w, d = LETTERS[c]; out += '<path stroke="%s" transform="translate(%.2f %.2f) scale(%.4f)" d="%s"/>' % (a if i < 4 else b, x, y, s, d); x += (w + gap) * s
    x += 6; box = x; holes = ''; x += 13
    for c in 'FX': w, d = LETTERS[c]; holes += '<path transform="translate(%.2f %.2f) scale(%.4f)" d="%s"/>' % (x, y, s, d); x += (w + gap) * s
    end = x - gap * s + 13
    return ('<g fill="none" stroke-width="16">%s</g><mask id="fx" maskUnits="userSpaceOnUse" x="0" y="0" width="999" height="100"><rect width="999" height="100" fill="#fff"/><g fill="none" stroke="#000" stroke-width="19">%s</g></mask>'
            '<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" fill="%s" mask="url(#fx)"/>' % (out, holes, box, y - 12, end - box, 100 * s + 24, b)), end
def svg(w, h, body): return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %.0f %.0f" role="img" aria-label="BRAINIAC FX"><!-- SPDX-License-Identifier: MIT, tools/make_logo.py -->%s</svg>\n' % (w, h, body)
def main():
    for d in ('/assets/logo', '/docs/assets'): os.makedirs(ROOT + d, exist_ok=True)
    put = lambda p, s: open(ROOT + p, 'w').write(s)
    for name, a, b in (('dark', MINT, AMBER), ('light', '#00714a', '#9a5b00'), ('black', '#000', '#000'), ('white', '#fff', '#fff')):
        t, x = word(a, b, 124, 22, .56); e, l = svg(100, 100, emblem(a, b)), svg(x + 1, 100, emblem(a, b) + t)
        put('/assets/logo/emblem-%s.svg' % name, e); put('/assets/logo/logo-%s.svg' % name, l)
        if name == 'dark': put('/docs/assets/emblem.svg', e)
        if name in ('dark', 'light'): put('/docs/assets/logo-%s.svg' % name, l)
    put('/docs/assets/mark.svg', svg(100, 100, emblem(MINT, AMBER, 8, 3))); print('wrote assets/logo/ and docs/assets/')
if __name__ == '__main__': main()
