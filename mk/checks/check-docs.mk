CHECKS += check-docs
#| the developer docs (`mk/docs.py`, docs/nav.txt): every page docs/nav.txt lists is there with a
#| title and a lead and builds; every link from a page to a file leads to a file, and to a part of
#| a page that the page has; in the built pages, every link to an address of the docs (a page, a
#| page's own text, the style, the script) has its file, and the made llms.txt has a line for every
#| announced page; every repository path and every `make`
#| target a page names in code marks exists, a path as git has it or as a rule of the Makefile makes
#| it, so a checkout with a build in it and one without give one answer; no em dash; site/docs.css's color tokens are site/blog.css's value for value, the
#| ones blog.css lacks are design/tools/designdef.py's, and no color stands outside the two token
#| blocks; each table of the pages' translations (site/i18n/docs/) is a list of texts for a page
#| and a language there are, and a translation keeps its English text's code, links, tags and
#| names (a text with no translation shows in English, and fails nothing), and no text lacks a
#| translation that another page's table has

check-docs:
	@python3 mk/docs.py --check
