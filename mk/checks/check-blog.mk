CHECKS += check-blog
#@ handhelds
#| zyperos.com's blog, built as Cloudflare Pages builds the site (mk/blog.py): title and
#| description lengths, structured data, every link and picture reaching a file (or a path in
#| `_redirects`, such as `/tip`), a share picture of its own for every page but the home, drawn in each
#| language (its row in mk/site_share.py), every post in the sitemap, llms.txt and llms-full.txt, the landing page's
#| colors, and each handheld page (site/handhelds/) in the sitemap and llms.txt, with its own llms.txt, share card
#| and structured data (SoftwareApplication, HowTo, FAQPage, BreadcrumbList), and an install or a download on it only
#| where a published release runs on the handheld; and the home page, every post and
#| handheld page in each of ZyperOS's languages (site/i18n/, mk/site_i18n.py, mk/blog_i18n.py): each built, in the
#| sitemap, with hreflang links to the others, and every text translated, its marks and links kept;
#| and the number of handhelds in README.md, on the home page, in its languages and on the README's numbers picture,
#| each held to the cards of the Devices page (mk/devices_page.py), which has one for each handheld the release runs on
