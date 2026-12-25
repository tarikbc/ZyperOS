#!/usr/bin/env python3
"""Build static Russian Regular/SemiBold faces from a licensed Inter VF.

    python3 tools/russian-font.py /path/to/InterVariable.ttf

Lexend, the UI's face (DESIGN.md 4), has no Cyrillic, so in Russian the
launcher draws every role in Inter: Regular for all but the title, SemiBold
for the title, cut to what ZyperOS writes. Needs fontTools; the output fonts
are shipped, no runtime dependency.
"""
import hashlib
import json
import sys
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools import subset

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import i18n


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    source = Path(sys.argv[1])
    chars = set(range(0x20, 0x180))
    for lo, hi in ((0x0400, 0x04FF), (0x2000, 0x206F), (0x2116, 0x2116)):
        chars.update(range(lo, hi + 1))
    errors = []
    for string in i18n.parse(errors):
        for value in string.text.values():
            for text in value if isinstance(value, tuple) else (value,):
                chars.update(map(ord, text or ''))
    if errors:
        raise SystemExit('\n'.join(errors))
    for _, name, _, _ in i18n.LANGS:
        chars.update(map(ord, name))
    metadata = {'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
                'source_url': 'https://github.com/rsms/inter', 'faces': {}}
    for name, weight in [('ru-menu.ttf', 400), ('ru-title.ttf', 600)]:
        font = TTFont(source)
        # Inter also has an optical size axis (opsz); pin it to its default
        # too, so the instance is fully static and its gvar drops out
        axes = {'wght': weight}
        if 'fvar' in font and any(a.axisTag == 'opsz' for a in font['fvar'].axes):
            axes['opsz'] = next(a.defaultValue for a in font['fvar'].axes if a.axisTag == 'opsz')
        font = instantiateVariableFont(font, axes, inplace=True)
        options = subset.Options()
        options.hinting = False
        options.layout_features = ['kern', 'ccmp', 'locl', 'mark', 'mkmk']
        options.name_IDs = ['*']
        options.name_legacy = True
        options.name_languages = ['*']
        sub = subset.Subsetter(options=options)
        sub.populate(unicodes=chars)
        sub.subset(font)
        for record in font['name'].names:
            if record.nameID in (1, 4, 6, 16, 17):
                family = 'ZyperOS Russian UI'
                style = 'Regular' if weight == 400 else 'SemiBold'
                text = {1: family, 4: family + ' ' + style,
                        6: 'ZyperOSRussianUI-' + style, 16: family, 17: style}[record.nameID]
                record.string = text.encode(record.getEncoding())
        font['head'].modified = 3406620153  # stable timestamp, not build wall clock
        font.recalcTimestamp = False
        path = ROOT / 'design/fonts' / name
        font.save(path)
        check = TTFont(path)
        cmap = check.getBestCmap()
        assert 'fvar' not in check and check['OS/2'].usWeightClass == weight
        assert all(c in cmap for c in range(0x0410, 0x0450))
        metadata['faces'][name] = {'weight': weight, 'bytes': path.stat().st_size,
                                   'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
        print(name, weight, path.stat().st_size)
    (ROOT / 'design/fonts/russian-fonts.json').write_text(
        json.dumps(metadata, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
