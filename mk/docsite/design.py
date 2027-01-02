# SPDX-License-Identifier: GPL-3.0-only
"""Embed the design reference in each edition of the developer documentation."""
import html
import json
import re
import shutil
from pathlib import Path
from urllib.parse import quote

import docs
from . import rules

DESIGN = '/docs/system/design/'
SOURCE = docs.ROOT / 'design/reference'
SCRIPTS = ('tokens.js', 'library.js', 'registry.js', 'clock.js', 'installer/data.js',
           'installer.js', 'motion.js', 'sleep.js', 'player.js', 'handhelds.js', 'components.js', 'reference.js')
# The Markdown renderer owns tags, URLs and code. Only translate its prose.
PROTECTED = re.compile(r'(<(?:pre|code|kbd|script|style)\b[^>]*>.*?</(?:pre|code|kbd|script|style)>|<[^>]+>)', re.S)


def load(path):
    return json.loads(path.read_text(encoding='utf-8'))


def json_text(obj):
    return json.dumps(obj, ensure_ascii=False, separators=(',', ':'))


def payload(folder, name):
    return json.loads((folder/name).read_text().split(' = ', 1)[1].rstrip(';\n'))


def stylesheet():
    # Scope the standalone viewer's controls to the reference. The surrounding
    # header, navigation and search inherit only the standard docs styles.
    css = '\n'.join((SOURCE/f'{part}.css').read_text() for part in ('reference','handhelds','components'))
    css = css[css.index('* {box-sizing:'):]
    css = css.replace(':root {', '& {').replace('body {', '& {')
    css = css.replace('[data-theme=light] img.mask', '[data-theme=light] & img.mask')
    return '#design-view {\n' + css + '\n}\n'


def prepare(out, folder):
    """Share media and scripts across languages. Only the small text files vary."""
    dest = out / DESIGN.strip('/')
    if folder != dest:
        shutil.copytree(folder, dest, dirs_exist_ok=True, ignore=shutil.ignore_patterns('offline.js', 'index.html'))
    for name in SCRIPTS:
        if (SOURCE/name).is_file():
            shutil.copyfile(SOURCE/name, dest/name)
    (dest/'embedded.css').write_text(stylesheet())
    lib = payload(folder, 'library.js')
    lib['sections'] = load(SOURCE/'sections.json')
    # The compact native data contains screen and control metadata. Always
    # render prose from the current Markdown, including line links.
    lib['rules'] = rules.chapters()
    lib['notes'] = rules.notes()
    lib['pipeline'] = guide()
    lib['chunkedDownload'] = (dest/'download.json').is_file()
    programs = re.search(r'"theater":(\{.*\})\} \};', (folder/'installer/data.js').read_text())
    return lib, payload(folder, 'tokens.js'), json.loads(programs[1])


def translate_html(source, words):
    pieces = PROTECTED.split(source)
    for i in range(0, len(pieces), 2):
        raw = pieces[i].strip()
        translated = words.get(html.unescape(raw))
        if translated is not None:
            pieces[i] = pieces[i].replace(raw, html.escape(translated, quote=False))
    return ''.join(pieces)


def messages(folder, code):
    if code == 'en':
        return {}, {}, {}
    labels = load(folder/code/'labels.json')
    words = load(folder/code/'rules.json')
    for key, text in labels.items():
        if not text.strip() or sorted(re.findall(r'{\w+}', key)) != sorted(re.findall(r'{\w+}', text)):
            raise docs.Fault(f'{code}: check design translation of {key!r}')
    return labels, words, load(folder/code/"pipeline.json")


def written(chapters, notes, sections, pipeline, tokens):
    """{table: the texts it has to translate} of what is written in this
    repository: design/DESIGN.md, the reference's sections and
    design/library/README.md. `make check-design` asks for these, so that a
    change to DESIGN.md says what its translations lack before the site does."""
    titles = {r['title'] for r in chapters}
    for heading, links in sections:
        titles.update(links.values())
        if heading:
            titles.add(heading)
    identifiers = set(tokens['themes']['dark']['color'])
    for table in ('space','shape','type','motion','curves','layout'):
        identifiers.update(tokens[table])

    def prose(markup):
        for part in PROTECTED.split(markup)[::2]:
            key = html.unescape(part).strip()
            if key not in identifiers and re.search('[a-zA-Z]', key):
                yield key

    words = set(notes.values())
    for r in chapters:
        words.update(prose(r['html']))
    return {'labels': titles, 'rules': words, 'pipeline': set(prose(pipeline))}


def guide():
    """design/library/README.md as the reference shows it"""
    return docs.Page(dict(file='design/library/README.md', kind='home'), {}, {}).body


def validate(code, lib, tokens, programs, labels, words, pipeline):
    if code == 'en':
        return
    # Require all visible records in every edition. Data keys and C names
    # stay in English so routes, profiles and source links are interchangeable.
    needed = written(lib['rules'], lib['notes'], lib['sections'], lib['pipeline'], tokens)
    for key in ('assets','animations','components'):
        for item in lib[key]:
            needed['labels'].update((item['name'], item['group']))
            if item.get('description') and not item['description'].startswith('UI_GLYPH_'):
                needed['labels'].add(item['description'])
    for item in lib['controls']:
        needed['labels'].update((item['title'], item['hint'], item['group']))
    for group, items in programs.items():
        needed['labels'].add(group)
        needed['labels'].update(label for _, label in items)

    for table, translated in (('labels', labels), ('rules', words), ('pipeline', pipeline)):
        missing = needed[table] - translated.keys()
        if missing:
            raise docs.Fault(f'{code}/{table}.json: {len(missing)} missing entries, including {sorted(missing)[0][:100]}')
    for key in needed['rules']:
        if key.startswith('[ ] ') and not words[key].startswith('[ ] '):
            raise docs.Fault(f'{code}: preserve the checkbox in {key[:80]}')


def localized(lib, compiled, words, pipeline):
    # Use the same localised Markdown for the interactive implementation guide
    # and its no-script article. Preserve the stable English routing keys.
    lead = re.search(r'<p class="lead"[^>]*>(.*?)</p>', compiled, re.S)[1]
    body = compiled.split('<div class="prose">', 1)[1].split('</div>\n<p class="page-source">', 1)[0]
    return dict(lib, guide=f'<p>{lead}</p>{body}',
                pipeline=translate_html(lib['pipeline'], pipeline),
                rules=[dict(r, html=translate_html(r['html'], words)) for r in lib['rules']],
                notes={k: words.get(v,v) for k,v in lib['notes'].items()})


def use_captures(out, library, directory):
    def image(path):
        localized = Path('captures') / directory / path if directory else Path(path)
        if library['chunkedDownload']:
            localized = localized.with_suffix('.webp')
        if not (out / DESIGN.strip('/') / localized).is_file():
            raise docs.Fault(f'Missing screen {localized}. Run make design-review.')
        return localized.as_posix()

    # Copies of the small records keep the English source immutable. The
    # screenshot paths are relative to the same media root in every edition.
    library['components'] = [dict(c, light=image(c['light']), dark=image(c['dark']))
                             for c in library['components']]
    library['devices'] = [dict(d, shots=[image(path) for path in d['shots']])
                          for d in library['devices']]


class Reference:
    def __init__(self, out, edition, compiled, data):
        self.edition = edition
        lib, tokens, programs = data
        self.url = edition.base + DESIGN
        self.labels, words, pipeline = messages(SOURCE/'i18n', edition.lang['code'])
        validate(edition.lang['code'], lib, tokens, programs, self.labels, words, pipeline)
        self.sections = lib['sections']
        self.labels['Design system'] = edition.ui['design']
        self.labels['Handhelds'] = edition.ui['handhelds']
        self.links = self.navigation()
        translated = localized(lib, compiled, words, pipeline)
        use_captures(out, translated, edition.lang['dir'])
        self.library = translated
        self.index(out, translated, tokens, programs)
        path = out / self.url.strip('/') / 'library.js'
        path.write_text(f'window.designRoot = {json_text(DESIGN)};\n'
                        f'window.designLabels = {json_text(self.labels)};\n'
                        f'window.library = {json_text(translated)};\n')

    def text(self, key):
        return self.labels.get(key, key)

    def navigation(self):
        items = []
        for heading, group in self.sections:
            if heading:
                items.append(f'<p>{html.escape(self.text(heading))}</p>')
            for key, label in group.items():
                items.append(f'<a href="{self.url}#{key}">{html.escape(self.text(label))}</a>')
        return ''.join(items)

    def head(self):
        links = [f'<link rel="stylesheet" href="{DESIGN}embedded.css">']
        for name in SCRIPTS:
            folder = self.url if name == 'library.js' else DESIGN
            links.append(f'<script src="{folder}{name}" defer></script>')
        return '\n'.join(links)

    def static_sections(self, article):
        """Make rail and device links usable without scripts, too."""
        lib = self.library
        a = html.escape
        rules = {r['title'].split()[0]: r for r in lib['rules']}
        references = {'colors':'3.1', 'typography':'4.', 'spacing':'5.', 'motion':'8.',
                      'sounds':'9.', 'installer':'15.', 'checklist':'13.'}
        items = []
        for _, links in self.sections:
            for key, label in links.items():
                # The Markdown guide already owns some headings, e.g. sounds.
                if f'id="{key}"' in article:
                    continue
                title = a(self.text(label))
                if key == 'handhelds':
                    body = ''.join(
                        f'<figure id="handhelds/{d["id"]}"><img loading="lazy" alt="{a(d["name"])}" '
                        f'src="{DESIGN}{d["drawings"]["front-dark"]}"><figcaption>{a(d["name"])}</figcaption></figure>'
                        for d in lib['devices'])
                elif key == 'screens':
                    body = ''.join(
                        f'<figure><img loading="lazy" src="{DESIGN}{c["dark"]}" alt="{a(self.text(c["name"]))}">'
                        f'<figcaption>{a(self.text(c["description"]))}</figcaption></figure>' for c in lib['components'])
                elif key == 'components':
                    body = '<ul>' + ''.join(f'<li>{a(self.text(c["title"]))} <code>{c["symbol"]}</code></li>'
                                            for c in lib['controls']) + '</ul>'
                elif key == 'pipeline':
                    body = lib['pipeline']
                elif key == 'assets':
                    body = f'<a href="{DESIGN}library/manifest.json">{a(self.text("Manifest"))}</a>'
                elif key == 'animations':
                    body = f'<a download href="{DESIGN}animation-art.zip">{a(self.text("Download animation art"))}</a>'
                elif key == 'guide':
                    body = '<a href="#design-article">' + a(self.text('Generator reference')) + '</a>'
                else:
                    rule = rules.get(references.get(key, '1.'))
                    path = 'design/DESIGN.md' + (f'#L{rule["line"]}' if rule else '')
                    body = f'<a href="{docs.SOURCE}{path}">{a(self.text(rule["title"])) if rule else title}</a>'
                items.append(f'<section id="{key}"><h2>{title}</h2>{body}</section>')
        return '<div class="design-static prose">' + ''.join(items) + '</div>'

    def embed(self, article):
        fallback = article.replace('id="content"', 'id="design-article"', 1)
        return f'''<noscript>{self.static_sections(article)}{fallback}</noscript>
<div id="design-view">
  <main id="content" tabindex="-1"></main>
  <dialog id="viewer" aria-labelledby="viewTitle"></dialog>
  <div id="status" role="status"></div>
</div>'''

    def index(self, out, lib, tokens, programs):
        path = out / self.edition.lang['dir'] / 'docs/search.json'
        rows = load(path)
        # The guide and the sound playground used to share #sounds.
        # Keep Markdown results distinct from the interactive sections.
        section_keys = {k for _, sections in self.sections for k in sections}
        for row in rows:
            route, _, anchor = row['u'].partition('#')
            if route == self.url and anchor in section_keys:
                row['u'] = route + '#guide/' + anchor
        kind = html.unescape(self.edition.word('Reference'))
        tr = self.text

        def add(title, part, description='', heading='Design system'):
            rows.append(dict(k=kind, t=tr(title), p=tr(heading), u=self.url+'#'+part,
                             x=tr(description)[:190], w=2))

        for _, group in self.sections:
            for part, label in group.items():
                add(label, part, self.edition.ui['blurb'] if part == 'overview' else '')
        for c in lib['controls']:
            add(c['title'], 'components/'+c['key'], c['symbol']+' · '+tr(c['hint']), 'Components')
        for item in lib['components']:
            add(item['name'], 'screens/'+quote(item['name'],safe=''), item['description'], 'Screens')
        for item in lib['devices']:
            add(item['name'], 'handhelds/'+item['id'], item['id'], 'Handhelds')
        for rule in lib['rules']:
            add(rule['title'], 'rules/'+rule['id'], docs.text_of(rule['html']), 'Design rules')
        by_id = {}
        drawings = [a for a in lib['animations'] if a['group'] in ('Systems','Folders')]
        for asset in lib['assets'] + drawings:
            by_id.setdefault(asset['id'], []).append(asset)
        for key, variants in by_id.items():
            asset = variants[0]
            terms = [key, *(tr(item['name']) for item in variants[1:])]
            add(asset['name'], 'assets/item/'+quote(key,safe=''), ' · '.join(terms),
                tr('Assets & sprites')+' · '+tr(asset['group']))
        for n, item in enumerate(lib['animations']):
            if not item.get('still'):
                add(item['name'], 'animations/item/'+str(n), item.get('description',item['path']),
                    tr('Animations')+' · '+tr(item['group']))
        for group, entries in programs.items():
            for key, title in entries:
                add(title, 'animations/stage/'+quote(key,safe=''), key, tr('Animations')+' · '+tr(group))
        for category in ('space','shape','layout','motion','type'):
            section = {'motion':'motion', 'type':'typography'}.get(category, 'spacing')
            heading = {'motion':'Motion', 'type':'Typography'}.get(category, 'Spacing & shape')
            prefix = {'motion':'MS_', 'type':'TYPE_'}.get(category, '')
            for key in tokens[category]:
                name = 'DS_' + prefix + key.upper().replace('-','_')
                add(name, section+'/'+name, lib['notes'].get(key, key), heading)
        for key, value in tokens['themes']['dark']['color'].items():
            add('--'+key, 'colors/'+key, value+' · '+tokens['themes']['light']['color'][key], 'Color')
        for file in lib['sounds']:
            voice, name = file.split('/')
            title = tr(name.split('.')[0].replace('-', ' ').capitalize())
            add(title + ' · ' + tr(tokens['sound']['voices'][voice]['name']),
                'sounds/'+quote(file,safe=''), file, 'Sound')
        path.write_text(json_text(rows))
