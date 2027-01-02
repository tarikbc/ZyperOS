# Developer documentation

Keep the instructions, code, and captions in Markdown. Put presentation rules
in the site templates. A reader can open the Markdown file without a browser.
A template can show the same material as a procedure, an API page, or an
interactive example.

## Choose where to edit

| Change | Owner |
|---|---|
| Text, steps, or a code sample | The Markdown file from `docs/nav.txt` |
| API names, types, and function descriptions | `sdk/include/zyper/zyper.h` |
| Page order, groups, facts, and interactive views | `docs/nav.txt` |
| Home page content | `docs/index.md` |
| Standard home renderer | `mk/site_docs_home.py` |
| Routes, Markdown copies, and standard HTML | `mk/docs.py` |
| Translated text | `site/i18n/docs/` and `mk/site_docs_i18n.py` |
| Navigation, the header, home page artwork, and article layouts | `mk/docsite/` |
| Design rules, models, assets, and animations | `design/` and `design/reference/README.md` |

## Add a page

Write the title as a level 1 heading. Put a short introduction below it.
Use level 2 headings for the main sections. Link to the source files with
relative paths. Keep commands in fenced code blocks.

Add the page to the correct group in `docs/nav.txt`. Select `tutorial`,
`guide`, `system`, or `reference`. For a tutorial, number the step headings.
The generator puts the first screenshot of a step beside its instructions.

## Add a visual example

Use a `widget` line after the page declaration. A widget is an optional view
of existing information. Keep the written steps complete.

```text
page first-app tutorial sdk/docs/start.md
widget lantern-run
```

| Widget | Data source | Result |
|---|---|---|
| `lantern-run` | Tutorial C blocks, SDK screen captures and run commands | A playable browser example with screen sizes and code tabs |
| `example-gallery` | The example headings and their screenshots | A visual index with links to C source |
| `device-links` | The SDK handheld table and the handhelds in the exported library | Thumbnails and links to interactive models |
| `multiplayer-modes` | The ZyperNet comparison table | Filter the columns by equipment using the four menu icons. Keep the column order from the launcher. |
| `design-link` | The design reference | A link from an app guide to the design system |

For a new widget, add its name to `WIDGETS` in `mk/docs.py`. Connect it in
`mk/docsite/shell.py`. Read the source data in the build. Use local assets.
Keep scripts and styles specific to that view. Add the labels in each language.
Check keyboard access, small screens, reduced motion, and the fallback without
JavaScript. Keep the visibility switches in `docs/nav.txt` in effect.

## Edit the home page

The home page has four level 2 sections. The first contains the introduction,
two links and a note. The next two contain lists. Each item has a Markdown link,
a description and a caption. Use blank lines between them. The last section
contains level 3 headings and paragraphs.

## Translate the design reference

Use `site/i18n/languages.json` for the language list. Keep the Markdown
guide and its translations in the normal docs workflow. The interactive
reference uses `design/reference/i18n/<code>/`.

| File | Contents |
|---|---|
| `labels.json` | Controls, section titles, filters, captions, and gallery names |
| `rules.json` | Text from `design/DESIGN.md` and token descriptions |
| `pipeline.json` | Text from `design/library/README.md` |

Keep each English source string as the key. Keep placeholders such as
`{count}` in the translation. Preserve the leading `[ ] ` on checklist
items. Never translate code, button identifiers, paths, or route keys.
A changed line in `design/DESIGN.md` needs its row changed in all ten
`rules.json` in the same commit: `make check-design` names each one that is
missing, and the site does not build without it.
Run `make check-docs-review` after a change. The build reports missing
records and invalid placeholders.

The first translation pass used machine translation for long rules.
Review each technical claim against the English version before publication.
Select **English original** in a translated rule to compare both versions.

The design section uses the same header, side navigation and search index
as every other page. One media directory supplies all languages. Only
the launcher captures and the text change with the language.
A translated URL keeps the same fragment for each control, screen,
asset, and animation.

## Build and check

Run these commands from the repository root. Use Python 3.12 or later.
See `design/reference/README.md` for the design build dependencies.

```sh
make check-docs
make check-docs-review
python3 -m http.server 8742 --bind 127.0.0.1 --directory build-native/docs-review
```

Open `http://127.0.0.1:8742/docs/`. Use a different port if a preview already
uses this port.

`make docs-review` reuses the local design build. Run `make design-review`
first when artwork or the design reference changes. Set `DOCS_DESIGN` to use
a different prepared design directory.

The reviewer checks all localized routes, original heading IDs, source links,
Markdown copies, search indexes and metadata. Run `make check-blog check-site-paths`
for the standard site build.

### Browser checks

Start the local preview server. Use the Playwright and Chrome installation
from the design build. Specify a Chrome executable with `CHROME` if needed.

```sh
NODE_PATH=build-native/design-tools/node_modules node mk/docsite/check-design.cjs
```

The check opens each language in headless Chromium. It tests search,
the language menu, narrow screens, the component controls, asset downloads,
and all four ZyperNet choices.

## Website build

Cloudflare Pages runs `sh mk/site.sh _site` on main. The script builds the
standard documentation first. It then applies the same layout, translations,
and interactive views as the local preview. The Markdown URLs remain stable.

Edit text in Markdown. Edit interactive controls in `design/reference/`.
For a change to native images, fonts, tokens, or screen data, run
`make docs-media`. This builds the native examples and updates the archives
in `site/docs-art/`. Include those files in the same change.

The exporter uses lossless WebP for screenshots. It reuses original model
files and fonts from the repository. It records their paths in `sources.json`.
The website build needs only Python's standard library. It prepares the
library download in 16 MiB parts. The browser joins the parts into one ZIP
when a reader requests it.

Run `make check-site-paths` to compare the full site with a build from its
declared inputs. Check the local site with the browser test above.
