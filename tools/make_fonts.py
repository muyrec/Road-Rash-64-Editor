#!/usr/bin/env python3
"""Rebuilds src/fonts.inc from the .ttf files in res/. Run from the project folder."""
def arr(p, n):
    d = open(p, 'rb').read()
    return 'static const unsigned char %s[%d] = {%s};\n' % (n, len(d), ','.join(map(str, d)))
open('src/fonts.inc', 'w').write('// Made by tools/make_fonts.py from res/*.ttf (Barlow, SIL Open Font License 1.1)\n' + arr('res/body.ttf', 'FONT_BODY') + arr('res/head.ttf', 'FONT_HEAD'))
