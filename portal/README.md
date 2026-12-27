# The ZyperOS Board

Bugs and ideas for ZyperOS, at https://zyperos.com/board. Anyone reads it.
People sign in with Discord, Google or Apple (no password) to post, vote,
comment and follow; developers sign in with GitHub to claim work. Someone
with no Discord, or whose Discord refuses the message, hears of updates by
email, through Resend (`RESEND_KEY`).
Updates wait 10 minutes to be joined and a person gets one email in 6 hours at
most. A comment tells the person who posted the item and the developers on it; a
developer's comment tells everyone who follows it too, and one person's comments
within an hour are one update. Who comments follows the item from then on, as who votes
does, and one press on Follow ends it; its reporter and developers are left as they are. Signing in by email goes the same way, at most 40
links a day; with no `RESEND_KEY` both need `SEND_EMAIL` "on" (Cloudflare's Email Service). A new
request shows as New until a maintainer (anyone with write access to this
repository) accepts it. Until then it is in no list for visitors, but its link works
for everyone: someone who is not signed in sees its title and its text, marked as
waiting, and nothing else of it (`waitingPage` in `src/pages/request.js`). That page is
never kept nor indexed, and its preview has no word of the reporter. The post form
and Zyper's on Discord say so before they are sent, and each post from them has a mark
(`waiting_link:<id>` in `settings`). An item with no mark stays for signed-in people: one from
before, from a test report, or posted in someone's name. A blocked person's New item, a
draft and a hidden item are not there.
A PR that says `Fixes zyperos.com/board/12` (or
`Part of ...`) links to it. The word is the first of its sentence, best on a line of
its own; the address may be a Markdown link, and several go with commas and "and".
Quotes, code, comments and an address with no word link nothing (`parseLinks` in
`src/pr-links.js`; the "Board item" check of a pull request reads with it too, and says when
an item is only named). The merge and the release that has it move it to
Ready to test (an rc) and Released (a final), and everyone who follows it
hears so, by email or as a Discord message from Zyper: one for a release, however
many of its items a person follows ("A release, in parts", below).

A maintainer can make a link too: on the item's page (Manage), in the review queue, or
with the MCP's `link_pr`. It moves the item in public, as a merge does: its history, its
step, its followers' messages and the author's bones. GitHub is asked for the pull
request (`askPull` in `src/github.js`), so its state, merge and author are never typed. The
same link again does only what is missing, so it finishes one that was cut short. A link
made so can be taken out, there or with `unlink_pr`, until it moved the item; one that the
pull request's text makes is changed in that text.

A maintainer edits a post's title and text on the item's page, or with the MCP's
`edit_post`, which goes through the same `saveEdit` and leaves the kind, the handheld and
the board as they are. Its draft keeps the SHA-256 of the words it replaces (`was`), so
one that is older than somebody's edit of them is refused.

One Cloudflare Worker (`src/index.js`) draws every page on the server, with
one D1 database (`migrations/`), pictures in R2, and email through
Cloudflare's Email Service. Its look is the site's: `public/board/board.css`
carries the tokens `make design` writes (`design/tools/designdef.py`), and
`tools/gen-header.mjs` copies the site's header and list of handhelds in.

## How a text is drawn

A post and a comment are kept as they were typed. `public/board/richtext.js` draws one
when a page is made (`rich()` in `src/richtext.js`), and in the browser for Preview, so
both show the same: `**bold**`, `*italic*`, `` `code` ``, blocks between lines of
` ``` `, `- ` lists, `1. ` steps (also in a list), `> ` quotes, `## ` headings,
`[words](address)` and a bare address. Its head says how it stays safe and quick. Each
piece of the text is escaped there, so a new mark is added there and nowhere else, with
its case in `test/richtext.test.js`.

Most posts are plain words or a pasted log, so a mark counts only where nobody writes it
by chance: `__init__`, `*.sh` and a `>` in the middle of a log stay. Words that are not
the address itself have its host after them. An address is no link in a
post that waits for acceptance, nor in a comment from a young account (`src/trust.js`). Where a text goes out as words (the page's
description, the search, the index by meaning) `plain()` takes the marks away, and a
translation that lost one shows as plain words. The original of a translated text and
"Show the change" show it as it was typed, and so do the MCP's tools.

## Tests

Node 22 or newer (`.nvmrc` says 24).

```sh
cd portal
npm install
npm test            # or, from the top: make check-board
```

## Running it on your computer

```sh
npx wrangler d1 migrations apply board-dev --local -c wrangler.dev.toml
npx wrangler dev -c wrangler.dev.toml --var ORIGIN:http://127.0.0.1:8787
```

## Setup, once (for `wrangler.dev.toml` first, then `wrangler.toml`)

1. **Database and pictures:** `npx wrangler d1 create board-dev` (and `board`),
   then put each `database_id` in its toml; `npx wrangler r2 bucket create
   board-media-dev` (and `board-media`).
2. **Email:** in Cloudflare, Email Service on the zyperos.com zone, with the
   sender `board@zyperos.com` allowed for the `EMAIL` binding. For the
   updates' emails on Cloudflare's free plan, a Resend account with
   zyperos.com as a domain: its API key (sending access, that domain only)
   goes in `RESEND_KEY`. Its free plan sends 100 emails a day; one over that
   is not sent, and its update stays on the bell.
3. **Turnstile:** a widget for `zyperos.com` (and the try-out host); its site
   key goes in `TURNSTILE_SITE_KEY`, its secret in `TURNSTILE_SECRET`.
4. **Discord sign-in:** Zyper's application, OAuth2: add the redirect
   `https://zyperos.com/board/signin/discord/callback` (and the try-out one).
   Its client secret goes in `DISCORD_CLIENT_SECRET`. `DISCORD_TOKEN` is
   Zyper's bot token, for the messages it sends.
5. **GitHub sign-in:** the GitHub OAuth app "ZyperOS Board", with two
   redirects: `https://zyperos.com/board/signin/github/callback` and the
   try-out one. Its id is in `GITHUB_CLIENT_ID`, its secret goes in
   `GITHUB_CLIENT_SECRET`.
6. **GitHub token:** a fine-grained token for this repository, read-only:
   Metadata and Contents. It asks who has write access, which release has
   a merge, and the stars and contributors the README's numbers show. It goes
   in `GITHUB_TOKEN`.
7. **Webhook:** this repository's Settings > Webhooks: payload URL
   `https://zyperos.com/board/hooks/github`, content type JSON, a secret, and
   the events Pull requests and Releases. The secret goes in
   `GITHUB_WEBHOOK_SECRET`. For a live Control Room, these too: Pull request
   reviews, Pull request review comments, Issue comments, Pushes, Check suites,
   Check runs and Workflow runs. With them off it still works, a minute behind.
8. **Import token:** a long random string in `IMPORT_TOKEN`, for
   `tools/import.mjs` at the launch.
9. **Google sign-in:** Google Cloud Console, a project, APIs & Services >
   OAuth consent screen (External, the app name and support email; scopes
   openid, email, profile, which need no review), then Credentials > Create
   OAuth client ID > Web application, with the redirects
   `https://zyperos.com/board/signin/google/callback` and the try-out one.
   Its id is `GOOGLE_CLIENT_ID` in both toml files; `sh tools/set-signins.sh
   prod` (or `dev`) puts its secret in `GOOGLE_CLIENT_SECRET`.
10. **Apple sign-in:** developer.apple.com > Certificates, Identifiers &
   Profiles: an App ID with Sign in with Apple, a Services ID (its identifier
   goes in `APPLE_SERVICES_ID`) with Sign in with Apple configured for the
   domains `zyperos.com` and the try-out host and the return URLs
   `https://zyperos.com/board/signin/apple/callback` and the try-out one, and
   a key with Sign in with Apple (its Key ID in `APPLE_KEY_ID`, the
   downloaded .p8 file in `APPLE_PRIVATE_KEY`); the Team ID goes in
   `APPLE_TEAM_ID`. The ids are in both toml files; the same script puts the
   key file in `APPLE_PRIVATE_KEY`. The Board signs its own
   short client secret with the key for each sign-in, so nothing needs
   renewing every 6 months.

11. **Tips (`src/tips.js`):** in Stripe, a webhook to
   `https://zyperos.com/board/hooks/stripe` with the events
   `checkout.session.completed`, `checkout.session.async_payment_succeeded`,
   `charge.refunded`, `charge.dispute.created` and `invoice.paid` (the later
   months of a monthly tip; without it the Board counts only the first); its
   signing secret goes in `STRIPE_WEBHOOK_SECRET`. No Stripe API key: the Worker never acts on the
   account. Every Payment Link on the tip page has the metadata
   `project=zyperos-tip` (other payments are passed over) and goes to
   `https://zyperos.com/tips/thanks` after the payment, with nothing in the
   address: the thank-you page opens by a cookie of the browser that paid.
   The repository's owner says yes to each name at `/board/inbox/tips`, and
   makes the Treat Giver role there: that role alone, no rank. The thank-you
   page offers the role from then on. An anonymous tip shows without a check:
   it has no text. The page there, which nobody else can open, shows the money
   that came in, each currency by itself, and every tip, private ones too.

`sh tools/set-secrets.sh dev` (or `prod`) asks for each one in turn, makes the webhook secret and the import token by itself, and puts the webhook secret on the clipboard for GitHub's form. By hand, each secret, typed at the prompt (add `-c wrangler.dev.toml` for the try-out):

```sh
npx wrangler secret put DISCORD_CLIENT_SECRET
npx wrangler secret put DISCORD_TOKEN
npx wrangler secret put GITHUB_CLIENT_SECRET
npx wrangler secret put GITHUB_TOKEN
npx wrangler secret put GITHUB_WEBHOOK_SECRET
npx wrangler secret put TURNSTILE_SECRET
npx wrangler secret put IMPORT_TOKEN
```

## ZyperBot, the first review of each new post

ZyperBot (`src/zyperbot.js`) reads each New post before it reaches a
maintainer, and picks one step with Claude (the Anthropic API). It looks for the post's
goal on the Board first, not its words: it reads the Board's index (the id,
status and title of every item on the Board and of the ideas closed as not
planned) beside the 20 items nearest by meaning (with their match, no lower
limit) and the 10 that share the most words, never ordered by votes. It
follows the maintainers' standing decisions in `src/zyperbot-decisions.js`, one line each
with the item that holds it; edit that list when a decision changes. It is
the Board's own, with its own account, and works for every maintainer alike.

A maintainer's own post is Accepted at once and never waits for a review. ZyperBot
reads it once in its first day, only for the same thing already on the Board:
it merges the post when it is sure (Undo puts it back on the board), and says so
on that maintainer's bell when it is not. A post for a new handheld game console
is accepted, one item a model, so people can vote.

From a new post to its row in the Control Room (For you, below):

1. The post is translated (as before) and waits for ZyperBot. It has no
   row in For you, and is not in the MCP's inbox (it is in `with_zyperbot`), the
   header's count or #mod-log's notice. The open Triage station lists it, with
   **Review it now**: the post is a row at once, and ZyperBot still reads it when
   its turn comes (the setting `review_now` has those posts).
2. The 15-minute timer sends the waiting posts as one Message Batch (half
   price) when `ZYPERBOT_BATCH_SIZE` wait or the oldest has waited
   `ZYPERBOT_BATCH_WAIT` minutes. The rules, the decisions and the index are
   one cached prefix the batch's posts share. A later tick reads the results.
3. Then ZyperBot takes its step when it is sure of it: its answer says how
   sure (high, medium or low), and only a step at `ZYPERBOT_CONFIDENCE`
   (high) or above runs. Any other is **Needs your call**, with its step
   and why on the row.
   - **Accept, merge, or close** (with a comment): ZyperBot takes the step
     itself, at once, in its own name, and the reporter hears it as from a
     maintainer. The points an accept or a merge gives are held until its
     Undo window ends (7 days), then count; a bug's toy comes then too. It closes only as a game's own bug, not enough to go on, or
     already done; a close comment with a link, an address or an email is a
     maintainer's call instead. The open Triage station lists what ZyperBot did in
     the last 7 days, each with its one line why and an **Undo**: the post goes
     back to New and is a row again (an accept's points taken back, a merge's votes
     given back, a close's comment hidden).
   - **Needs your call:** no step; the post is a row with
     ZyperBot's line and the items to look at. A post that may not fit
     ZyperOS, or that a standing decision says no to, is always this:
     ZyperBot never closes a post as not planned. Zyper says so in the staff
     channel (`DISCORD_REVIEW_ID`), once, with ZyperBot's line and a link to the
     row, unless a maintainer opened the Control Room since. That is the
     one thing the maintainers hear on Discord: replies, logs, claims and
     posts open for a while stay on the bell, with no message and no email.
   - **More context needed:** ZyperBot asks the reporter itself, at once, in
     its own name, with a short note (left out when it carries a link, an
     address or an email). The post waits on the reporter (the open Triage
     station lists it, as does the MCP's `waiting_on_reporter`). Their answer sends
     it back to ZyperBot once, with what they wrote; no answer in 7 days and
     it is a row, saying so. A maintainer's or a developer's own ask on a New post
     waits in the same way, and its answer brings the post to the maintainer, not
     to ZyperBot: one rule says where each post is, `statesOf` in
     `src/zyperbot-queue.js`. Nobody else can take the name ZyperBot.
4. A batch not ended after `ZYPERBOT_BATCH_LIMIT` minutes is cancelled. A
   post its batch did not answer, or that Claude declined in it (a batch
   takes no fallback model), is read alone, two a tick, with the fallback.

A post that asked to join an item has "Merge into #N" on its row, and
one that ZyperBot read has its step. Any other has "Merge into…": that page says what
the post looks like, the nearest item first with its votes, and merges into it in one
press.

A post is never held back: with ZyperBot off (no key, the key or the model
refused, the day's reviews spent) or after `ZYPERBOT_WAIT_MAX` minutes of
waiting, it is a row as before, and ZyperBot still reads it when it
can. One review a post, and one more after its reporter's answer: an edit
does not review it again; Review again on its row does (and drops its
drafts). It sends only the post's title, text and fields, the reporter's own
comments after its ask, and the Board's index and nearest items: never logs,
pictures, videos or who posted (only that a maintainer did, when so).

Use a key for the Board alone, in a Claude Console workspace of its own with
a monthly spend limit, so a key that leaks costs no more than that limit and
is revoked without touching anything else. The key lives only in the Worker's
secrets: it is never in this repository, never logged, and never in what
Claude reads, so no post can make ZyperBot repeat it. What one review may
cost is held by the post's own limits (title and text length) and by 4,000
output tokens; what a day may cost, by `ZYPERBOT_DAILY`.

Without the key it is off, and every post is a row as before. When
the API refuses the key or the model, the Control Room's alarm **ZyperBot is
stopped** says so, and it tries again each tick.
`wrangler.toml` sets:

- `ZYPERBOT_CONFIDENCE`: how sure ZyperBot must be to take a step itself
  (`high`; `medium` lets more through); below it, the post is a maintainer's.
- `ZYPERBOT_DAILY`: reviews and failed tries in 24 hours at most (40; `"0"`
  turns it off); a post stops being tried after 3 calls with no answer.
- `ZYPERBOT_BATCH_SIZE` (5) and `ZYPERBOT_BATCH_WAIT` (120 minutes): when a
  batch goes. At about 20 posts a day, about 4 batches, and a post reaches a
  maintainer about 2 hours 15 minutes after it came in, at most.
- `ZYPERBOT_BATCH_LIMIT` (180 minutes): a batch not ended by then is
  cancelled. `ZYPERBOT_WAIT_MAX` (360 minutes): the longest a post waits.
- `ZYPERBOT_MODEL`: `claude-opus-5-5`, with the API's default fallback model
  when it declines. `ZYPERBOT_EFFORT`: `low` (or medium, high): on 53 of my
  own decisions it took the same step as medium on 47, agreed with me on 4
  more, and cost a third less.

Each review keeps its model, its tokens (input, cache read, cache write,
output) and its cost (`bot_reviews`). The MCP's `similar` tool is the same
search, for a review by hand. What the last week cost:

```sh
npx wrangler d1 execute board --remote --command "SELECT COUNT(*) AS reviews, SUM(cost_micro) / 1e6 AS dollars, AVG(cost_micro) / 1e6 AS per_post FROM bot_reviews WHERE created_at > (unixepoch() - 7 * 86400) * 1000"
```

## Deploy

```sh
npx wrangler d1 migrations apply board --remote
npx wrangler deploy
```

`wrangler.toml` routes `zyperos.com/board*` to the Worker, in front of the
site on Cloudflare Pages. Check that the Worker answers there:
`curl -sI https://zyperos.com/board | grep x-board` shows `x-board: 1`.

The try-out Board: `npx wrangler deploy -c wrangler.dev.toml`, on workers.dev
with its own database; set its `ORIGIN` to the address wrangler prints.

## When the database refuses

D1's free plan has a limit of rows for a UTC day. Past it every query, reads and
writes, throws until 00:00 UTC. The default export's `fetch` (`src/index.js`) is the
one place that catches this (`dbRefused` in `src/db.js`: the two daily limits only;
any other error shows as one), and `src/soft.js` answers with no query:

- **The list, an item, the Pack:** the last copy a visitor was shown, with a line at
  its top that says from when it is. Each page drawn for a visitor with no Board
  cookie is kept for a day in the edge cache under a key with no version, and the
  list also in R2 (`pages/board-<language>.html`), once in 10 minutes for each
  language, for the data centres with no copy (`settings.page_copy_<language>` says
  when, so R2 is asked nothing). A signed-in person gets the visitors'
  copy; a page of theirs is never kept. A copy is a day old at most, and never from
  before something was removed: each step that may take something from what visitors
  see (an item hidden, closed, merged or taken down, a block, a hidden comment, an
  edit, a deleted account) writes a mark in R2 (`src/removed.js`; one
  that R2 does not take, tried twice, waits in `settings.removed_pending` for the next
  visitor's page, removal or tick), and a copy that
  began before the newest mark is not shown, nor any when the marks cannot be read.
  Every step on the website or by a tool marks, except the ones `onlyAdds` names. A
  change made by hand in D1 does not: open the item and save an edit after it. One
  case is left: R2 refuses a mark, goes on refusing it at every request until the
  database's limit is reached, and answers again during that outage. Then a copy from
  before that one removal can show.
- **Anything else:** a page with status 503 and `Retry-After`. A form's says that the
  step was not saved. A comment's shows its words again, to copy: going back may draw
  the item's page again, which is refused too. Its files are not kept. When the limit came
  after the comment was written, the page says that it was saved. Programs get JSON (`/board/mcp`, `/board/machine`, the stamp,
  the webhooks, `*.json`), and the README's pictures stay the last ones drawn (the one with
  items' titles only when nothing was removed since). What
  needs no database, such as the form for a new post, works.
- **A handheld's logs** (`POST /board/tickets`): checked as always, kept in R2 under
  their usual key with two markers, `held/<ticket>` and `heldby/<address, hashed>/<ticket>`,
  and answered with a ticket. Five from one address and 100 in all; past that the
  answers are the usual 429 and 503. The ticket gets its row when its link is opened
  with the database back, or the report is sent with it (`takeHeld` in
  `src/tickets.js`), so its usual hour starts then. What nobody came for in 48 hours
  is removed by the timer, logs and markers (`dropHeld`).
- **The timer** writes one row first (`settings.timer_at`) and ends when that is
  refused: a step that sends and then cannot write that it sent would send again each
  15 minutes.

None of this may stop a request that works: with R2 down, pages are drawn and steps
save as before. R2's free plan has 1 million writes and lists a month (Class A) and 10
million reads (Class B), so no page asks R2 anything except to write the list's copy,
and the timer looks at what is kept once an hour.

GitHub does not send a webhook again by itself: after such a day, redeliver the failed
ones (the repository's Settings > Webhooks > Recent Deliveries). Stripe does.

## The day's reads

The 5 million rows a day are for the whole Cloudflare account. When the Board uses them
all, every query of the account's other Workers fails too, until midnight UTC. So the
Board counts the rows it reads and brakes by itself. Every number and rule is in
`src/reads.js` (`READS`):

| Rows today | The Board |
| --- | --- |
| under 3,000,000 | as always |
| 3,000,000 | **careful**: it reads only what a person waits for |
| 4,000,000 | **stop**: no query at all, and it answers as "When the database refuses" says |

A million rows stay for the others. The next day begins at 0, so the Board comes back
by itself at 00:00 UTC. When D1 refuses before that, because others used the rows, each
request that needs it is answered as "When the database refuses" says.

**The count.** `guard()` gives the Worker's `env` a database that counts what D1 says
each query read, at each way in: a request, the timer, Zyper's forms. A form of query
that it does not know is refused, not left uncounted: use `all()`, `run()`, `first()`
or `batch()`. The sum is one setting for each UTC day, `rows_read:<date>`, kept for 30
days. An isolate writes what it counted as one statement, after 5,000 rows, when a step
is reached, or 15 seconds after the first row when there are 200. It asks for the sum
once a minute at most. When the sum cannot be read or written, for any reason, the Board
goes on as the last one it knows says and tries again after a minute; an isolate that
never knew one goes on as always. So the number can be too low by what isolates lost: under 200
rows for one that ends, and at worst 5,000 and one request for one that is cut short.
It never has what others in the account read: the other Workers, and `wrangler d1
execute`. The account's own number is on Cloudflare's dashboard.

**Careful.** Off until 00:00 UTC:

- The Control Room's live updates. The page says so, and opens by hand as always.
- The alarms and the queue in the answer to a machine's report. The report is kept, the
  answer says why (`paused`), and it still has the decisions that were answered.
- The MCP's `control_room`, `coordinator_rows`, `inbox` and `activity`, which tools ask
  for again and again: they answer one sentence. `events/poll` and `events/stream` keep
  their place and tell of everything later.
- The parts of a release that is out ("A release, in parts", below). They go on by
  themselves the next day, and the Control Room says so.
- The timer's jobs, except the marks of removals, the handhelds' kept logs and the count
  itself. Translations that failed, ZyperBot's reviews, the notice in the staff channel,
  emails about updates, the README's numbers, votes that time brings in and the alarms
  wait for the next day, and so do the daily jobs, when it is so at 09:00 UTC already.
- The README's pictures: the last ones drawn. And the posts like yours that show as a
  title is typed: Post still looks for them.

Everything else works: the list, items, posts, comments, votes, signing in, tips, Report
a Bug and the answers in For you.

**Stop.** A request that began before it goes on to its end, a minute at most, so no
step is cut in the middle.

The Control Room says the day's number at its foot, with when the next step comes at the
last hour's rate and how many writes made the number (few of them on a day of much use
would mean that isolates lose their counts, and D1 has a limit for writes as well), and `control_room` has it as `reads_today`. The alarm **The day's
reads run out** is amber from 2,400,000 and red from the first step.

## A release, in parts

The free plan gives each call of the Worker, a request or a tick of the timer, 50
requests to other services, 1,000 queries of D1 and 10 ms of processor time, and what a
request still does when its caller hangs up may be cancelled (Cloudflare's docs, Workers
> Platform > Limits, read on 2026-12-24). GitHub hangs up after 10 seconds. A release
moves many items and each asks GitHub, so the work is not done in the webhook's request
(`src/release.js`):

1. **The webhook** writes the release down (`settings`, `release_work:<version>`) and the
   versions a bug can be found on, in one transaction with the delivery's number, and
   answers. It asks GitHub nothing.
2. **The timer** does a part at each tick (`PART`): 8 items at most, and no new one after
   12 requests to other services, since the tick's other jobs need up to 30. The
   README's numbers, which can take 33, wait meanwhile, and the 09:00 UTC tick, which has
   the daily jobs, does no part. So 49 items are 7 ticks, a little under 2 hours. An rc's
   test run is made first, before any item moves: testers wait for it.
3. When no item is left, a final's next tick **closes** the season.
4. Then each person who follows some of the items hears of the release **once**, with
   all of them in one Discord message or email. On the bell each item has its line at once.

An item that GitHub does not answer for is tried on 3 ticks, after the others. Then it is
left to a person, and the Release station names it. Redeliver, on GitHub, has those tried
again, and changes nothing else: the same event twice, a tick cut short anywhere, two
ticks at once and two releases close together all end in the same state (the rules are at
the head of `src/release.js`, and `test/release.test.js` cuts a release short after each
of its queries). The station shows how many items are done, the alarm **A release's items
stand still** is red after an hour with no step forward, and `control_room` has both
(`release_out`).

**Stop the parts by hand**, with no deploy (each line is after `npx wrangler d1 execute
board --remote --command`):

```sql
"INSERT OR REPLACE INTO settings (key, value) VALUES ('release_stopped', strftime('%s', 'now') * 1000)"
```

A part that runs goes on to its end, a minute or two; no other begins. The Release
station is amber and says since when, and the alarm for a release that stands still stays
off. Emails whose turn came before still go. **Go on** from where it was, at the next tick:

```sql
"DELETE FROM settings WHERE key = 'release_stopped'"
```

**Forget a release** that was written down by mistake (published, then deleted on
GitHub). Stop the parts first, look at how far it is, then take its row away and put the
newest versions back:

```sql
"SELECT value FROM settings WHERE key = 'release_work:1.1.9'"
"DELETE FROM settings WHERE key IN ('release_work:1.1.9', 'release_notes:1.1.9')"
"UPDATE settings SET value = '1.1.2,1.1.3-rc.1' WHERE key = 'versions'"
```

This moves no item back: one that is Released already stays so, and a season that ended
stays ended. The same version published again after that begins anew; with its row still
there, it changes nothing. Then let the parts go on.

**A maintainer's own item** gets no post on Discord: not when it ships, and not for the
rank or the toy it brings. Its bones count, and who follows it hears of it as before. An
item that a maintainer posted for somebody else is that person's, with their posts
(`deliverShouts` in `src/discord.js`).

**A post to #general** that was cut short, or that Discord gave no answer for, may be
there or not, and Discord does not say it later. It is never posted again by itself: after
10 minutes the Release station is amber and says so, and a maintainer answers on
`/board/discord` ("It is there", or "Post it"). `shouts.sent_at` keeps the state
(`src/discord.js`).

## A pull request's events

GitHub's events of one pull request can be cut short, fail, come two at once or out of
order, or come again days later. `onPull` in `src/github.js` holds these rules, and
`test/cut-short.test.js` tests them:

- **Begun, then seen.** An event is kept in `webhook_deliveries` as begun
  (`begun:<pull request>:<action>:<delivery>:<what>`) before the work, and its number as seen
  after all of it. Redeliver does what is missing, and each line, move, bone and toy once.
  One message can be lost: the Discord one to a reporter with no account, when the cut
  comes between the move and it. One item that always fails does not hold the others.
- **The newest counts.** `settings` keeps, for each pull request, GitHub's `updated_at` of
  the newest event taken (`pull:<number>`), and an older one writes nothing. A merge is the
  end: nothing opens it again. A reopen is newer than the close, so it opens the links again.
- **After the merge nothing older counts.** The merge has the newest text. A link that an
  older text has and the merge's has not was taken out by somebody, so a late "opened" or
  "edited" links nothing, moves nothing and tells nobody. One from outside with no link
  waits in the review queue as merged.
- **A link that a maintainer took out stays out** (`takenOut`), whatever the pull request's
  text says and whichever of its events comes, until a maintainer links it again. The
  item's history is the record: the newest line about that link says it.
- **A maintainer's link** obeys the same rules (`linkPr`). A merge that an event told of
  meanwhile makes it a merged link, a close that is not older refuses it, and no older event
  opens a merged one again.

The alarm **An event from GitHub did not end** is on when an event is begun for more than 10
minutes, amber, and red for a close, which may be a merge that nobody counted. It names the
pull request and the delivery: press Redeliver for it (the repository's Settings > Webhooks
> Recent Deliveries). It ends when that event ends.

GitHub sends a delivery again for 3 days. After that the alarm asks for a hand instead: set
the link (the item's page, Manage) or the item right. It does not end by itself while
something is missing. It ends in one of two ways:

- **The Board has what the event would have given** (`missingOf` in `src/github.js`):
  its links, and for a merge the step of each item that it fixes and the author's bones,
  when the author gets some. If only those are missing, the alarm says so: the same link
  made again by hand (the item's page, Manage) pays them, and never twice. What the event
  would give stands in
  the id of the event's row, `begun:<pull request>:<action>:<delivery>:<what>`: `m` for a
  merge, `o` for one from outside, `u` and GitHub's number of a merge's author, then each item with `f` (Fixes) or `p` (Part of). The
  timer takes the row away.
- **A maintainer presses Done by hand** in the Pull requests station (`src/event-ends.js`).
  The station's alarm notes keep who pressed it and for which event. No tool can press it.

## Emails in a day

Resend's free plan sends 100 emails a day for the whole account. Sign-in links may take
40 of them (`LINKS_A_DAY` in `src/auth/email.js`) and updates 40 (`A_DAY` in
`src/notify.js`), 10 at a tick; the rest go the next day.

## Days and time zones

A day on a page is the reader's: "In today", the bars of the last days, Tips' days and
months, "yesterday", a date with no clock. `src/zone.js` has the zone and the days.
The zone is, in this order:

1. The cookie `zy_zone`. On a page of a person who is signed in (it has the bell), the
   script writes the name of the browser's zone in it, and nothing else. The server takes
   only a name that the runtime knows. A visitor gets no such cookie.
2. The zone that Cloudflare finds for the connection (`request.cf.timezone`): for a
   person's first page, and for a visitor's page that is not kept.
3. UTC.

So a person's first page has the connection's days. Behind a VPN that can be the zone of another
country, until the next page: the page is not read again for it, except the Control
Room, whose stamp has the zone. Clock times are the browser's from the start, since the
script writes them (`timeTag` in `src/when.js`).

- **What is kept has times, not days.** The Control Room's two kept values are one for
  every viewer. `line()` counts them by the days of the zone it is given, so a zone
  reads no more rows. GitHub is asked for the merges of the days that the last read did
  not have whole, one search of one day as a rule; the finished days are kept from it.
- **A page kept for visitors has no zone in its key**, and nothing of one zone in it.
  There `zone()` is UTC, and a day in words is a `<time data-day>` (`dayTag`) that says
  the full time in UTC until the script writes "yesterday" over it.
- **UTC by need**: the database's daily limit (`src/reads.js`), because D1 counts so.
  The Control Room says when that count starts again, as a clock time.
- **Neither**: ZyperBot's daily limit, and the limits of posts, comments and files. They
  count the last 24 hours, so no day begins for them.
- **Tools and JSON keep UTC**: `control_room` says so (`days`, `reads_today.day`), the
  times are ISO, and `day` in `/board/tips/latest.json` is a day of UTC.

## Files with a comment, and logs

The comment box takes up to 3 pictures, 1 video and log files with one button (`fileKind`
in `src/media.js` tells them apart). Logs go through the Logs block's own checks
(`checkLogs`, `keepLogs`): 10 MB each, the item's room (10, and 10 more after each ask for
logs, 50 in all), the person's day, and what is in an archive. A log is kept as the item's
(`media.kind = 'log'`, with its `comment_id`), stands under Logs, and opens only for who
sent it, the developers on the item's approved claim and maintainers. The comment says
only how many came with it, and a hidden comment leaves its log under Logs.

A maintainer can remove one log for good (`removeLog`): the file, its links and who read
it go, the history says who did it, and its sender is told. A log's slot is one past the
last one's, so the next upload has a place.

People send what they copied by hand too, so before a text log is kept, `src/log-secrets.js`
hides what they sign in with: the settings' keys that end in `.token`, `.password` or
`.key` (the rule of `secret_key` in `src/db.c`), the two accounts' names, and `password=`,
`psk=` and a sign-in in an address. The page says that it did, and what was found is kept
nowhere. The settings database itself is refused, and an archive that names it or a Wi-Fi
file. The text files of an archive are read
the same way as they unpack, and one with a sign-in in it refuses the archive with that
file's name, since an archive is kept as it came. A text that cannot be read (locked, damaged) refuses
it too. An archive with more than 32 MB of
text or 200 files is refused as well, since the Worker has little processor time for a
request. For the same reason only 128 KB of text are searched while the sender waits (`SOON`).
A log with more is kept first and searched in a request of its own (`searchLog` in
`src/media.js`), which the sender's page asks for, and else the first other person who opens
the log. Until then `media.type` says that it is not searched, and it opens for its sender
only. What is found then is hidden in a text, and an archive with a sign-in goes for good; the
sender gets an update with the reason. A handheld's own pack stays under both: the limits in `src/logcap.h` and `src/logpack.h`
are read by `test/log-secrets.test.js`, which makes the largest pack from them. When it turns
red, raise `LOOK_MB` or `FILES`. The handheld's own reports (`POST /board/tickets`) are not looked at:
the handheld has hidden these words already, and no report is lost over one.

Anyone signed in may add a log, with a comment or under Logs, and follows the item from
then on. A comment is whole or not there: a file that is refused refuses the comment, and
the page gives the words back. The page's script says which files are taken when they are
picked, in the server's words.

## The README's live pictures

The project's README shows two pictures the Board draws (`src/readme.js`),
in the launcher's light theme (Beard) and, with `-dark`, its dark one (Salt
& Pepper):

- `/board/readme.png` and `/board/readme-dark.png` (1280 x 700): the five
  open ideas with the most votes, then up to four items in progress or ready
  to test (the newest step first) and, while there is room, the latest
  released ones.
- `/board/readme-community.png` and `/board/readme-community-dark.png`
  (1280 x 230): card images written, people on Discord, GitHub stars and
  contributors.

The timer asks Discord (`DISCORD_TOKEN`, `DISCORD_GUILD_ID`) and GitHub
(`GITHUB_TOKEN`) for the numbers once an hour. The cards written are the
downloads of every release's card images, `ZyperOS-v<version>-<id>.img.xz`
for each device in `config/devices` (`src/gen/devices.js`'s
`RELEASE_IMAGES`), a test card's release (`test/...`) left out; a page
GitHub did not answer leaves the number before. The timer
and keeps them in the `settings` table (`community`). A picture is drawn
only from what is kept, so it never waits for them; a number not known yet,
such as Discord's on the try-out, is a dash. Each PNG is kept in R2
(`readme/*.png`) until what it shows changes, and goes out with
`Cache-Control: public, max-age=3600`, so GitHub's image proxy asks again
about once an hour. In the README:

```html
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://zyperos.com/board/readme-dark.png">
  <img src="https://zyperos.com/board/readme.png" width="640" alt="On the ZyperOS Board now: the most wanted ideas, and what is on its way">
</picture>
```

## The launch import

Requests moved here from Discord and GitHub go in as drafts only maintainers
see (New > Drafts to publish). A GitHub author is kept by the account's
number, never the login.

```sh
IMPORT_TOKEN=... node tools/import.mjs drafts.json --to https://zyperos.com
```

`drafts.json` is an array of `{kind, title, body, handheld, area,
origin_provider, origin_id, origin_name, origin_url}`. When an author signs in
with that Discord or GitHub account, their requests become theirs.

## The Control Room

`/board/control-room`, for maintainers: the whole line from a player's report
to a release, as eleven stations (Reports, Triage, Backlog, Work, Pull
requests, Build slots, Merge train, main, Test builds, Testers, Release). Each
has a number against a limit, a lamp, and a mode: Auto (it runs alone), Assist
(a tool does it and a person says yes) or Manual (a person does it). Over the
line is what waits for the maintainer who looks ("For you", below), under it are
twenty-one alarms, the machines and a log. The stations, the alarms and the log
only read; For you answers what the Board itself can answer. An open page follows
the Board within seconds (Live, below). The rules (limits, lamps, alarms, an item's stage) are
`src/control-room.js`; the words and the page are `src/pages/control-room.js`.

A link that leaves the room (an item, a pull request, the page to merge a post) opens in a tab of
its own, so the room stays as it was left; a station, a panel and an anchor stay in
this one. Every such link is made by `go` in `src/pages/parts.js`.

Three sources, each with its age on the page:

- **The Board's own rows**, read as the page is drawn.
- **GitHub**, in one read kept for a minute (`githubState` in `src/github.js`,
  `settings.control_room_github`): the open pull requests with their checks,
  what each contributor's one waits for, when each merge of the last
  days was, the releases, the checks that run now. It uses `GITHUB_TOKEN`. When GitHub does
  not answer, the last read stands and the page says how old it is; with no
  read at all, GitHub's stations show no number and the rest still shows.
- **A maintainer's machine**, for what only it knows: its build slots and
  their queue, its merge trains, a handheld in use, free disk, work folders,
  the last gates. `tools/board-report.py` (Python, standard library only)
  reads them and sends them once a minute. A machine silent for 5 minutes is
  shown as silent and its numbers leave the stations.
  A check's failures count toward "A check is not steady" from its last fix
  on main: the script's first lines say what a fix is.

A machine, once:

1. On the page, under Machines: Add a machine. Its token shows once (the
   Board keeps its SHA-256). Save it in a file only you can read.
2. Write `~/.config/zyperos/board-report.json` with the token file and this
   machine's folders (the script's first lines say what goes in it).
3. `python3 tools/board-report.py --print` shows the report and sends nothing;
   with no option it sends once; `--install` runs it each minute (a launchd
   agent with a copy of the script), `--uninstall` removes that.

A report is `POST /board/machine` with `Authorization: Bearer <token>`: lanes
of jobs that run and wait, and a few gauges. Any setup fits it:

```json
{ "lanes": [ { "name": "Build slots", "kind": "build", "slots": 3, "free": 0,
               "running": [ { "what": "make preflight", "who": "my-fix", "since": 1797960000000, "slots": 3 } ],
               "waiting": [ { "what": "make check", "who": "study", "since": 1797940000000, "slots": 3,
                              "session": "local_6d69abcd", "folder": "study", "lane": "first", "place": 1,
                              "kind": "checks", "pr": 1101, "item": 412, "class": 3 },
                            { "what": "merge train e", "who": "gate", "since": 1797950000000, "slots": 3, "place": 2 } ] },
             { "name": "Merge trains", "kind": "train", "running": [],
               "waiting": [ { "what": "Train e", "who": "gate", "since": 1797950000000, "prs": [1009, 1005],
                              "held_by": { "what": "make check", "folder": "study", "session": "local_6d69abcd",
                                           "since": 1797940000000, "slots": 3 } } ] } ],
  "gauges": { "disk_free_gb": 212, "folders": 148, "folders_changed": 12 },
  "gates": [ { "at": 1797900000000, "ok": false, "prs": 7, "kind": "full",
               "halves": { "macOS": { "listed": 477, "ran": 476, "left_out": 0, "skipped": ["check-cli"], "missing": ["check-desk"] },
                           "Ubuntu": { "listed": 477, "ran": 475, "left_out": 2 } } } ],
  "flaky": [ { "check": "check-pkkeys", "n": 5 } ] }
```

`kind` is `build`, `train`, `device`, `light` or `other`: the Build slots and Merge
train stations add up the `build` and `train` lanes of every machine that
reports; a `device` lane shows in its machine's block, a `light` one beside the
build slots (Light places, below). A job may say whose it
is: `session` (at most 80 of `A-Za-z0-9_-`), `folder` (the work folder it runs
in), `lane` (`first` for the priority lane, or empty) and `place` (its place in
the queue); a train that waits may say what holds it, `held_by`, the job at the
head of the queue. It may also say what it is: `kind` (`release`, `train`,
`preflight`, `checks`, `build`, `kit` or `study`), the pull request and the
Board item it serves (`pr`, `item`), its `class` in the build queue (1 release
builds, 2 merge trains, 3 work that goes first, 5 other declared work; none for
the rest), `kind_refused`, a kind that did not fit its command, and
`held_until`, an ISO time in UTC, when a hold keeps it from its start until
then. The open Build slots station lists the jobs that wait by class, each class
with its longest wait, and the holds in force with their end. The script takes
the places and the holds from the queue's own order script when its config names
one (`slots.order`). Limits: 8 lanes, 100
rows a lane (`waiting_total` says how many wait when the list is cut), 30 pull
requests a row, 200 characters a text, 20 gates, 5 checks, 60 sessions, 8 uses a
handheld, 6 rows of `usage`, 256 KB, 10 reports a minute. A report past a limit is refused whole, with the reason, and the kept
one stays. Its texts are data: shown escaped. A person has 5 machines at most.
Only a maintainer's machine is heard: its owner's role is asked of GitHub
again once a day, as on their own visits, and a blocked or deleted owner's
machine stops at once. Any maintainer may remove a machine.

**A gate** has a `kind`: `full` (both halves ran), `kept` (none ran: the train rests on
an earlier gate) or `no-docker` (the Mac's half alone). Of each half (`halves`: `macOS`,
`Ubuntu`) it may say the checks of the list (`listed`), how many `ran`, how many the
half's command leaves out (`left_out`), and by name, 20 at most, those that ran and said
they `skipped` and those that never ran (`missing`, with `missing_n` when there are more
of them than names). When `ran` and `left_out` do not
make `listed`, the gate did not pass, whatever its `ok` says. A half that is `null` has
numbers that cannot be read: a gate that says it passed is then not counted anywhere, and
its `ok` is kept as `null`; a failed one stays failed. Only full gates are in
"Gates passed". "Gates failed in a row", and its alarm, count the red ones since the last
full green one: a kept gate, and a green one without its Linux half, neither add to it nor
end it, and their marks are empty. The open Merge train station lists the newest five with
their kind and "ran 476 of 477"; a gate that gives no numbers says that they are not known. A
report with no `kind` in any gate shows as before, and an older Board drops the new fields.

A train that runs may have `rests`: it runs no gate of its own, and `rests.halves` has the
numbers of the gate it rests on when they are known. It shows with those and with no end. The
script reads it from the file `rests-on` in the train's own temporary folder.

The script reads the gates from the records that `merge-train.py` keeps: `kind`, `kept_from` (the
file of the record that a kept gate rests on, whose numbers it then has), and, on the part
with `half`, `listed`, `ran`, `left_out`, `skipped` and `missing`. The names are 20 at most,
so `left_out_n`, `skipped_n` and `missing_n` may give the whole numbers; one that cannot be
makes the half `null`. A train that rests on a gate of the same main and pull requests
only adds `merged` to that gate's record: it is still one gate, at the time in its `when`. A
kept record has no part with `listed`, the name of a file says nothing of the kind, and any
other field is ignored. A record with no `kind` is an old one and counts as a full gate. Each kind has its own usual length, so a gate without its
Linux half moves no other train's end.

**Light places** are for small jobs beside the build slots, with a queue of their
own. The script reads them when its config has the part, folders like those of the
slots (its first lines say each file):

```json
"light": { "name": "Light places", "locks": ["~/Library/Caches/ZyperOS/light/light.lock", "~/Library/Caches/ZyperOS/light/light.lock.2"],
           "queue": "~/Library/Caches/ZyperOS/light/light.lock.queue", "wrapper": "light-lock\\.sh" }
```

Their lane has the kind `light`. A job that runs has `until`, the end of its time in
milliseconds; one that waits may have `why`: `places` (none is free), `timing` (checks
that measure time run) or `train` (a merge train or a preflight may measure time at any
moment). The Build slots station says how many places are busy; open, it lists each job
with what is left of its time, then who waits and for what. A job that its machine still
reports a minute after its end is marked late. They count in no number, lamp or alarm of
the line. A machine with no such lane shows none of it. An older Board refuses a
report with a kind of lane it does not know, so every answer has `lane_kinds`, the kinds
that this one knows, and the script sends the light places only after an answer that
named `light`.

**Workers** are computers that work for a machine, under it in the Machines panel. Such
a computer has no token and sends nothing. The program that hands it its jobs looks at
it and writes what it knows to a file; the machine's script reads that file (its first
lines say the form) and opens no connection itself:

```json
"workers": [{ "name": "Laptop", "state": "~/Library/Caches/ZyperOS/laptop/state.json" }]
```

The report then has `workers`, 4 at most: `name`, `looked_at`, `answers`, `answered_at`,
`main` and `small` (its places), `running` (`size`, `place`, `what`, `for`, `since`,
`session`), `waiting` and `held`; times are in milliseconds (`src/worker-machines.js`).
The name is the config's, never the computer's own. By the time of the machine's last
report a worker `answers`, is `off` (a look was made and it did not answer) or is
`unknown`: its last look is more than 12 minutes old, so nothing is said of what runs
there. Workers count in no number, lamp or alarm of the line. An older Board leaves
them out and refuses nothing for them.

Of a job's command the script sends only the safe words: the program, a
script's name, make's targets and listed settings, the pull requests after
`--merge`. A command line can carry a secret, so every other word stays on
the machine.

**Live.** An open page asks `GET /board/control-room/stamp` each 15 seconds while
its tab shows: a short string that changes when what the page shows can have
changed (`stamp` in `src/control-room.js`: the count of changes in the Board's
tables, the newest alarm, each machine's last report; no page is drawn and GitHub
is not asked). When it is not the
page's own, the page is read again at once; each minute it is read anyway. What
comes from elsewhere is told, not waited for:

- **GitHub** tells the webhook of a change (Setup, step 7, has the events). The kept
  read of GitHub is still a minute old at least before a new one, so a burst of
  checks is one read. For a change that can move an alarm, the alarms' kept answer
  is read again after a minute, not 5.
- **A machine** sends its report each minute, and at once with
  `board-report.py --kick`, which does nothing within 10 seconds of the last
  report or while one is sent. `tools/session-state.py` calls it when a session
  begins to wait for a person and when that wait ends; a build queue's script can call it when a job
  starts or ends, in the background, so the job does not wait for it.

**Rows read.** D1's free plan gives 5 million rows read a day for the whole
account ("The day's reads", above, says how the Board stops before that). So what the line takes from the
Board's own tables is kept as one value (`keptBoard` in `src/control-room.js`,
`settings.control_room_board`): the tables are read again only after a write to one
of them, which triggers count in `changes` (`migrations/0038_reads.sql` and
`0043_kept_counts.sql`; a new table that the line reads needs its three triggers).
`changes` has two counts. Id 1 is for what visitors' pages show too, and id 2 for
what only the line reads: the drafts of maintainers' tools, a post's language and
Urgent. For `requests` the triggers name the columns, so a new column that a page
shows goes in `changes_requests_update`. What depends on the time now is not in the
kept value. `test/budget.test.js` has a budget of rows for each page and call on a
Board of the real one's size (`test/rows.js` counts them as D1 does): a change that
reads more than its budget fails there.

Some facts are kept on the item itself, by triggers in `0043_kept_counts.sql` and
`0044_fewer_reads.sql`, so every path that writes keeps them right. `votes_n` is its votes that count (the view
`vote_counts` has the rule), and `step_at` is when it came to its step: its last
change of status, which words and edits in the step do not move. `comments_n`,
`looking_n` (who is interested) and `fixed` (its work is
in main: a pull request that fixes it is merged, and none linked to it is still open
or a draft) are what the list shows beside an item (the view `item_counts`). Time alone also
brings votes in, when a young account is old enough: the Board's timer counts those
(`countSeasoned` in `src/trust.js`), so such a vote can count up to 15 minutes late.
Once a day the timer holds 45 items' numbers against their own tables
(`checkKept` in `src/kept.js`), so every item is looked at in 8 days. A wrong one
is not mended: it lights the alarm **A kept number is wrong**, with the item and
both values, since it means a way to write that the triggers miss. Find that, then
use the MCP's `recount`.

A visitor's list, item and Pack are kept until something changes, 5 minutes at most
(`cacheKey` in `src/index.js`, `PAGE_CACHE_SECONDS`): count 1 is in their key,
with the pages' version for what it does not count, such as a comment, and the versions
of the styles and the script, so a deploy that changes one has its pages at once. A kept page
costs 2 rows, a miss about 470 for the list and 38 for an item. The README's
picture is 18. A write that would change nothing is not made, since it ends every
kept page all the same. D1 counts a row once more when SQLite sorts it, so the
list and a version's page are sorted in the Worker.

The Control Room's page asks for nothing while its tab is hidden, and once when it
shows again. A machine's report alone makes no read of the tables: the page is made
from the kept value, about 280 rows with 14 new posts, and 1,600 after a change of a table.
A day of 24 busy hours, with 10 of them watched, is about 2.3 million rows (`VISIBLE` in
`test/budget.test.js`). It counts the page's most, one whole read a minute, and
300 other pages of maintainers at their worst (the bar's count, below). What is left to save, with
what it costs on that Board:

- **The Control Room's page after a change**, 0.95 million a day at most: each open
  item, each claim, and the posts of 8 days.
- **The reports while nobody looks**, 0.2 million: the line is read each 5 minutes
  for the alarms.
- **An item's page**, 0.2 million. Its kept page ends with a change of any item. A
  version of its own would help only a page that is opened twice in 5 minutes.

A search for similar items (as a title is typed, on the page to merge a post, for
ZyperBot and the MCP's `similar`) looks at every item's title and text. They are kept
ready in the isolate and in the edge cache (`src/words.js`), and the database is asked
only for the items that changed since, which `requests.words_v` tells
(`migrations/0050_heavy_reads.sql`): no row when none did, one for each that did, and
every item once for a data centre with no copy. A new column that a search uses goes in
that trigger. After D1 is put back to an earlier time, raise `FORM` in `src/words.js`, so
the copies are made anew.

What happened on a person's items (the MCP's `activity`, `events/poll` and
`events/stream`) is found by `src/mcp/happened.js`: by time for the last 6 hours, 5 to 40
rows, and item by item for a longer look back, some 750 for a person with 239 items.

The pack's ranking (the list's card and `/board/pack`) is one kept value
(`src/ranking.js`, `settings.pack_ranking`), 2 rows, with each person's rank in it. It is
made again, each bone that counts once, when `pack_changes` moved: triggers in the same migration count
each change of a bone, a name, a block, a test report's proof and the credits from before
the Board. A new source of the ranking needs its triggers too.

The rows of new posts search nothing. The page to merge a post makes that search, for
that post. Their words, who sent each and what ZyperBot says are a few rows for each
post that is drawn (`postDetails` in `src/maint.js`), 30 at most.

The bar's count is the lane's own (`waitsForYou` in `src/for-you.js`). The Control Room
counts its lane, so its number is exact. Every other page takes a number that is a minute old
at most (`waitsNow` in `src/control-room.js`): it is kept in Cloudflare's edge cache for
each maintainer, which costs no row and no write. The Control Room leaves its own number
there, and a maintainer's own change drops it. A page with a kept number reads nothing for
it; one that counts reads about 42 rows, or about 1,350 when a table changed since the line
was read. So 300 such pages in 10 hours, each at its
worst, are about 0.42 million rows, 8% of the day.

**What goes first.** The answer to a report has the work that goes first in the
build queue, `queue.first`, a list of `{ pr, item, why }`: every open pull
request of a contributor (`why` is `contributor`; anyone who is not the owner, a
member, a collaborator or a bot), then the open items marked
Urgent (`urgent`), then those planned for the next release (`release`), each
with its open pull requests, drafts too. An item with none has one entry with
no `pr`. It holds 200 at most (`firstWork` in `src/control-room.js` says what is
dropped first). The script keeps it as `queue-first.tsv` beside its cache: a
line each, `pr`, `item` and `why` with a tab between, for the queue's own
script.

**Urgent** is a maintainers' mark on an open item (`src/urgent.js`): in Manage
on the item's page, with a reason, or with the MCP's `set_urgent`. Only
maintainers see it. It is in none of the lists, pages, cards or MCP reads that
others get, it moves no time that they see, and its steps are not in `events`,
which everyone reads, but in `urgent_marks`, which the item's history shows to
maintainers only.

**Contributors wait** is on when a contributor's open pull request waits for us
(`waitsOf` in `src/github.js`): for a run to approve (GitHub holds its checks),
or for a review or an answer (not a draft, and no inside account commented or
reviewed after the contributor's last push, comment or review request). It is
red when one has waited 24 hours, or a run 1 hour. The Pull requests station
lists them first, the oldest first, and `control_room` gives them as
`contributors_waiting`. GitHub gives no time for a push: it is read from the
last commit's checks, or from the commit's own date when it has none.

**A job's label is wrong** is on when a kind did not fit its command in 3 jobs
or more of one session, of those a machine reports now.

**Work has no version** is on when an item is In progress and planned for no
version, so no release counts it and no version's page has it. It has only what a
maintainer can plan now. Three kinds are left out, and the tile says how many of
each, also when the alarm is off:

- a question to the reporter is open. It is left out for 7 days from the question;
  with no answer by then, the item is in the alarm again;
- a volunteer works on it: the claim is approved and no maintainer is in it;
- it is planned for a version after the next one.

The open Work station lists the items that are counted, and `control_room` gives
them with the alarm (`items`: `{ id, title, kind }`), the lowest numbers first, 50
at most, with `not_counted`: `{ waits_for_reporter, with_a_volunteer,
for_a_later_version }`.

**A session waits for you** is on when a session has waited for a person for 15
minutes, and red after 2 hours. A session that stopped after auto mode refused one
of its steps waits too, though it asks nothing (`kind` is `refused`, else `asks`).
**A session is gone** is on for a day when a
session's process stopped while it worked or waited, with no end said. Both name
their sessions in `control_room` (`sessions`: `{ title, since }`).

**Two sessions on one handheld** is on when two sessions used one handheld at once
in the last 10 minutes: the time from one's first call to its last overlaps the
other's, or one called while the other held the handheld's lock (`atOnce` in
`src/control-room.js`). Sessions that take turns do not light it. It names the
handheld and both.

### Handhelds in use, and the processor

The Machines panel says who uses each handheld on a maintainer's cables: a lock
folder says so only when somebody takes the lock, and work goes over plain `ssh`
and `scp`. So ssh itself writes a line for each call, and the report reads them.

1. Copy `tools/device-use` to a path with no space in it, and make it runnable:
   `install -m 755 tools/device-use ~/.config/zyperos/device-use`.
2. At the end of `~/.ssh/config`:

   ```
   Match host 10.42.* exec "~/.config/zyperos/device-use %h"
   ```

   It starts no program but `date`, says nothing and always ends well, so a call
   is not held up. A session that passes `-F none` to ssh is not seen.
3. In `board-report.json`, the key that opens the handhelds, and what to call each
   by its hostname:

   ```json
   "devices": { "key": "~/.ssh/handheld", "names": { "px2": "GKD Pixel 2", "r36s": "R36S" } }
   ```

A handheld is the other end of a USB cable's `/30` in `10.42.`. The script reads
its hostname once with that key, and again only after its address went away. A
lane of a handheld has `connected`, `uses` (the last 10 minutes, a session each:
`{ session, host, folder, n, first, last }`) and `last_use` (the last day: `{ session,
host, folder, at }`); a use with no session is a person's own terminal. No address
is sent.

`usage` is who uses the processor now, the 6 largest: `{ session, host, cpu,
mem_mb }`, a session with all that it started, or `{ name, cpu, mem_mb }`, a
program by its name. `cpu` is in percent of one core; `gauges.cores` and
`gauges.load1` say how many there are and how long their queue is. These names go
to the Board, for maintainers only.

### For you

The first thing on the page: one row for each thing that waits for this
maintainer. A press opens a row to its facts and its buttons, one row at a time
and with no script; `/board/control-room?row=<id>` opens one from a link. The
rows and their order are `src/for-you.js`, their words `src/pages/for-you.js`.
Each row is read from a source that is there already, and only a decision is kept
for the lane:

| Row | Its source | Answered |
| --- | --- | --- |
| `decision-<id>` | what a session of theirs asked with the MCP's `ask` (below) | on the row, or in the session at level 3 |
| `pr-<number>` | a contributor's pull request that waits for us | on GitHub, or "Not yet" on the row |
| `session-<id>` | a session on one of their machines that waits for a person, with its `ask`, `answers` and `blocked`, or that stopped after a refused step; after one minute of waiting (`ALARM.rowMin`), so a permission given at once is no row; not while a decision it posted says the same | in the session |
| `item-<id>`, `draft-<id>` | their tools' drafts, one row an item, a new post's by itself | on the row, as on `/board/inbox/sessions` |
| `post-<id>` | a New post that is ready for a maintainer; a draft of theirs on it is in the same row, as its first answer | on the row: accept, merge, close, hide, and block after 3 posts in 10 minutes |
| `close-<id>` | a reporter who asks to close what others share | on the row, as on the item's page |
| `claim-<id>` | somebody who asks to work on an item whose design is agreed | on the row, as on the item's page |
| `prlink-<number>` | a contributor's pull request with no Board item (`unlinked_prs`) | on the row: Link, Make an item, Not needed |
| `report-<id>` | a test report without logs of its build | on the report's own page |
| `publish` | the posts moved from Discord and GitHub that are not published, with their count | at `/board/control-room/drafts` |
| `alarm-<key>` | an alarm that is on and whose last note asks them by name | by its alarm |

A contributor comes first, then what holds the line, then the rest, and the
oldest first in each. A contributor's is a contributor's pull request, one with no
item, an ask to work on an item, a session that works on its branch, and the alarm Contributors wait. The line is held by a
session whose job a merge train waits for (the queue's own `held_by`), and by
the alarms with a red lamp's limits: `queue`, `held` and `gates`.

An alarm asks a person when its last note starts with "needs", then their first
name or their GitHub login: `needs <name>: <the decision>`. The rest of the note
is the row's question.

**Not yet.** A contributor's pull request is answered on GitHub. "Not yet", with the
maintainer's thoughts or none, changes nothing there: it takes the row out of that
maintainer's lists (`src/pull-holds.js`, `migrations/0047_pull_holds.sql`) until the
contributor does something new (a push, a comment or a review reply, a review request,
"ready for review", or a run that waits for approval), and for 14 days at most. New is
what came after the read of GitHub that the page showed, so a push that came just
before the answer counts too. The row then waits again and says why, with the old
words. While any maintainer's "Not yet" counts, the alarm `contributors` leaves that pull
request out, the Pull requests station says how many there are, and `control_room` marks
it in `contributors_waiting` (`not_yet: true`); another maintainer's lane still has the
row. As with a decision, only the person's own browser says it or takes it back;
`control_room` and `coordinator_rows` have those that count as `not_yet`
(`{ pr, author, title, said_at, note, until }`). A hold goes when its pull request is
open no more, or after 90 days.

**With the coordinator.** A maintainer may run one long session that coordinates
their others. Its machine names it in each report (`coordinator: { session, host,
beat }`, the part of the same name in the script's config), and the Board remembers
the last one a machine named. While the newest beat from the maintainer's own machines
is at most 90 minutes old, the coordinator is on duty, and the routine rows wait with
it first, in a fold under the others that the count leaves out: `draft`, `post`,
`close`, `pull`, `claim`, `prlink`, `report`, `publish`, and a session that waits for an answer or stopped after a refused
step. The maintainer may still answer one there. These are always the maintainer's own: a
decision, an alarm that asks them, a session that asks for a permission or shows a
form, and the coordinator's own session. A row that waited more than a day moves up,
and says so. With no coordinator on duty there is one list, with everything.
`control_room` says with whom each row is (`with`: `you` or `coordinator`) and when one
moves up (`up_at`); the read tool `coordinator_rows` gives the coordinator's rows alone,
with `on_duty` and `on_duty_until`.

A new post whose reporter was asked something and did not answer waits for the
reporter, whoever asked: it is in neither list until the answer, or until 7 days
passed (`statesOf` and `REPORTER_DAYS` in `src/zyperbot-queue.js`). A draft on it is a step that waits for an OK now, so it stays a row.

A row that was answered leaves the rows that wait at once: the page's script reads the
lane again right after the answer, with GitHub as it was read last (`?kept`). A
decision, and a pull request with "Not yet", is then in the fold "Answered" under them,
with what was answered, how far it is and Undo while it can be undone; any other row is
gone with its source. When GitHub gave nothing yet, or one of
their machines is silent, the lane says so in place of "Nothing waits for you."
`control_room` gives the rows that wait, in the same order, as `for_you`.

The 30 oldest new posts are drawn, with how many wait. The bar's Control Room has the
number of rows that wait for this maintainer, without those with the coordinator. A
link to a row that is gone (`?row=post-<id>`, `item-`, `close-`, `claim-` or
`report-`) opens the item, or the report. `/board/inbox`, the page To review of before,
leads here, and `/board/inbox/<id>` to that post's row (`test/old-addresses.test.js`); the addresses of its forms are the same.

A moderator (the Moderator role on Discord) may close, merge and hide a post and ask
its reporter, on the item's page, and does not see the Control Room. Nobody has that
role today: with the first one, this role needs a view of the posts alone.

**Decisions** (`src/decisions.js`, `migrations/0039_decisions.sql`,
`migrations/0046_decision_why.sql`). A session asks
its maintainer with six tools, for maintainers only (`src/mcp/decisions.js`):

- `ask { kind, level, who, since, rank, question, facts, answers, why, reply?, url?, session? }`:
  the kinds are `reply`, `approve`, `choice`, `board`, `session`; `facts` are
  `changes`, `breaks`, `touches`, `undo` and `more` (a list of `{ label, value }`); a
  reply is `{ to, url, text, exchange }`, or `{ to, url, messages, exchange }` for a place
  where it goes out as several messages (Discord), 1 to 10 of them. With its `session` (`local_...`), the row
  names the session and takes the place of its own row. 60 are open at most.
  Level 1 and 2 need two to four `answers`, the suggested one first, and `why`, one
  line of 200 characters at most that says why it is suggested.
- `decision { id, session? }` and `my_decisions { session? }`: the state (`open`, `answered`,
  `answered with a note`, `in work`, `done`, `withdrawn`, `expired`), the answer, and
  `maintainer_note`, what the maintainer wrote beside it. With no `session`, `my_decisions`
  also has `other_sign_in`: what another sign-in of the same tool asked, with no answer.
- `decision_progress { id, state, note?, session? }`: `in work` takes the answer and returns
  it, once; `done` closes the row. An answer with nothing to do goes to `done` at once.
- `revise { id, ... }`: new values for the fields given. `withdraw { id, why }`.

A reply with `messages` has a box for each on the row, with buttons to move and
remove it, and one to add a message at the end (`public/board/board.js`); without the script a box left empty is a message
that is not sent. The answer is the list (`answer.messages`, kept in `answer_messages`,
`migrations/0049_answer_messages.sql`), with how many there are (`answer.count`) and the
same words as one text (`answer.text`): the session sends each entry as its own message,
in order.

On the row the answers are options, the first one marked Suggested and picked, with
its `why` under it; nothing is written until Confirm. "Add your thoughts" (1,000
characters) goes with the answer, or alone with "Send only my thoughts". Alone it is no
answer: it approves nothing and needs no held button, `decision_progress` refuses it, and
the session reads `maintainer_note`, then asks again with `revise` (always a new
version) or withdraws.

The levels: 1 is one press. 2 changes production or cannot be undone: it needs all
four facts, shown right above its button, which is held for one and a half seconds and
says the picked answer. 3 is answered in its
session. **Level 2 is answered on the page only with `DECISIONS_LEVEL_2 = "1"` in
`wrangler.toml`; without it, such a row shows its facts and leads to its session.**

What an answer may do, each rule in the statement that writes it:

1. Only the person's own browser answers or takes an answer back: the session cookie
   and the Board's own form. No tool, token or report can, and nobody can for another
   maintainer.
2. An answer is for one version of what was asked, and a reply's is the exact text of
   its form. A change of the question, the facts, the answers or the draft is a new
   version: an answer before it counts no more, and the row says so.
3. An answer is taken once. Until then the row has Undo. One that no session took in
   a day has expired.
4. A session takes the answer before it acts, and acts on what that call returned.
   Its own decisions are those of its sign-in, not of a tool with the same name. A tool
   that signs in again is a new one, so a session that gives the `session` it asked with,
   through a tool of the same name, has its decisions back. One asked with no session
   cannot be given back: the session asks again and withdraws the old one.

An answered row is quiet in the fold Answered, with how far it is; an hour after it is
done it is a line under the rows, for a day. Each step is kept in `decision_steps`, with the tool and its sign-in,
whose newest one is part of the page's stamp. Rows go 90 days after they closed.

### Sessions

The Sessions panel shows each Claude Code session that works on ZyperOS on a
maintainer's machine: what it does, its branch and pull request, its last status
text, its jobs in the build queue, and, for one that waits, its question. No
model is asked anything: Claude Code's hooks write one small file for each
session, and the machine's report carries them. A question is answered in the
session itself.

1. Copy `tools/session-state.py` to a place that a branch change does not move,
   for example `~/Library/Application Support/ZyperOS/session-state.py`.
2. Name the folders that count in `~/.config/zyperos/session-state.json`. A
   session anywhere else is not reported, and with no file none is:

   ```json
   { "roots": ["~/src/ZyperOS"] }
   ```
3. Add its hooks to `~/.claude/settings.json`, with the copy's full path. Each is
   `async`, so a session never waits for it, but the last, which must run before
   the session closes:

   ```json
   { "hooks": {
     "SessionStart": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "UserPromptSubmit": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "PreToolUse": [ { "matcher": "AskUserQuestion|mcp__ccd_turn__wrap_up", "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "PostToolBatch": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "PermissionDenied": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "Notification": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "Stop": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "StopFailure": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "async": true, "timeout": 10 } ] } ],
     "SessionEnd": [ { "hooks": [ { "type": "command", "command": "/usr/bin/python3", "args": ["/path/to/session-state.py"], "timeout": 5 } ] } ]
   } }
   ```
4. The report reads the files with no more setup. `sessions` in
   `board-report.json` names another folder (`dir`), and which app runs a session
   by the path of its program (`apps`, a list of `{ match, name }`).

What a person types is never in a file. A session's own words are: its title,
its status text (its first sentence only, when a turn ends with none of its own)
and its question go to the Board, for maintainers only. What may be a secret is
left out as "…", by the hook before it stores a text and by the report again
before it sends one (`redact`, the same in both scripts): known keys, what
follows `Bearer`, `Basic` or a label such as `password:`, a URL's user, UUIDs,
private keys, and long tokens that read as noise. A secret in plain words, with
no label, cannot be told from other words. The home folder is `~`. In a report,
`sessions` is a list of at most 60:

```json
{ "session": "0123abcd-1", "host": "local_6d69abcd", "folder": "my-fix", "branch": "fix/lamp",
  "title": "Mend the lamp", "model": "a-model", "app": "Claude",
  "state": "waits", "why": "answer", "since": "2026-12-22T20:00:00Z", "seen": "2026-12-22T20:00:00Z",
  "started": "2026-12-22T18:00:00Z", "turns": 3, "recap": "The fix is in. Nothing is pushed.",
  "ask": "Push it?", "answers": ["Push it", "Not now"], "blocked": true, "background": 0,
  "refused": 1, "refused_what": "Bash: [Irreversible Local Destruction]" }
```

`state` is `working`, `waits`, `idle`, `ended` or `gone` (its process stopped with
no end said; `why` is then the state it had). `host` is the app's id of the
session, the same as a job's `session`. `refused` is how many steps auto mode
refused in the turn, until the next prompt, and `refused_what` the last one: the
tool and the reason, never what the tool was given. A title and a branch have 120 characters
at most, a folder 200, `refused_what` 120, `recap` 400, `ask` 200, a model 60, an app 40, and there
are 4 answers of 40 at most.

The twenty-one alarms are kept over time (`src/alarms.js`, tables `alarms` and
`alarm_notes`): when each went on and off, who handles it and what they wrote.
Which alarm is on is only the line's rule in `src/control-room.js`;
`recordAlarms` there writes the changes: on the Board's timer, before
`take_alarm`, and from the machines' reports at most once in 5 minutes for the
whole Board, because it reads the whole line (`alarmsForReport`), or after a
minute when GitHub told of a change that can move one. An alarm has
one open row at most. One that comes on again within 15 minutes goes on in its
row, with its start, holder and notes; later it is a new row. "Review waits" counts the viewer's own drafts, so its row is open
when it is on for any maintainer. A lit tile says since when, who took it and
the last note; the open station lists the notes of the last week. Rows go 90
days after their alarm went off.

The answer to a report is `{ "ok": true, "lane_kinds": [...], "alarms": [...], "queue": { "first": [...] }, "decisions": [...] }`:
every alarm as `{ key, level, on, since, taken_client }`, and the work that goes
first. It is the last answer kept in
`settings.control_room_alarms`, 5 minutes old at most. The script keeps the alarms in
`~/Library/Caches/ZyperOS/alarms.json` (beside its cache), so a watcher on the
machine reads a file and asks the Board nothing. `decisions` are the answers that
wait for a session of that machine's owner, as of now (`{ id, session, client,
answered }`, never the words): the script keeps them in `decisions.json`, so a
watcher can tell the session. The keys of the alarms: `queue`, `held`,
`gates`, `checks`, `conflicts`, `contributors`, `review`, `flaky`, `bot`,
`reporter`, `disk`, `machine`, `label`, `unplanned`,
`asks`, `lost`, `device`, `kept`, `reads`, `parts`, `events`.

The same line is the MCP's `control_room` tool, for a maintainer's coding tool:
what waits for this maintainer (`for_you`: `{ id, kind, rank, since, who,
question, about, from, level, answered_in, facts, url }` and the numbers of what
it is about), each job with its `session`, `folder`, `lane`, `kind`, `pr`, `item` and `class`,
the light places when a machine has them (`light`: `{ places, running, waiting }`, with
`until` and `late`, or `why`), each machine's `workers` with their `state`, who waits for us (`contributors_waiting`: `{ pr, author, waits_for, since, not_yet? }`),
each alarm with its `key`,
`since`, `taken_by`, `taken_client` and `note`. Three more tools handle an
alarm, each with `{ key, note }` (a note is 300 characters at most):

- `take_alarm`: this tool handles it. Refused while another holds it (another
  person, or another tool of the same person) and its last note is under 30
  minutes old.
- `alarm_note`: its holder adds a note.
- `release_alarm`: its holder lets it go, with a last note. A note that starts
  with `needs <name>:` puts the decision in that maintainer's For you.

They are no public change: they run at once, with no draft, and each is kept
with the tool's name. The holder may still write after the alarm went off.

`set_urgent` with `{ id, on, why }` sets or takes off an item's Urgent mark, in
the same way: maintainers only, at once, with no draft, kept with the tool's
name. `why` (1 to 300 characters) is needed when `on` is true. `recount` with `{ id }`
counts an item's kept numbers again, or every item's with no `id`, and says which
were wrong.

## Connecting a coding tool (MCP)

The Board is an MCP server at `https://zyperos.com/board/mcp`. A tool signs
in with OAuth in the browser: you sign in to the Board (GitHub or Discord)
and allow it on a consent page. With Claude Code:

```bash
claude mcp add --transport http zyper-board https://zyperos.com/board/mcp
```

Then run `/mcp` in Claude Code and choose the server to sign in.

- **Read the Board** (always): search, one item (with its comments,
  Helpful votes, and links to its pictures and videos), your work, a
  version's plan, an rc's tests, and (maintainers) what waits for review and
  what became of your drafts (waiting, ran with its link, or dropped), and the
  Control Room.
- **Change things** (always): claim, comment, post, Works / Still broken,
  and (maintainers) plan a version, area, Needs design, Urgent, Done means, and take
  a Control Room alarm, write on it or let it go. A
  maintainer's public changes (comments, posts, accept, close, merge, a pull
  request's link made or taken out, a post's title and text edited, questions to reporters, an area of site or
  Discord, Needs design) become drafts that wait for that maintainer at
  `/board/inbox/sessions`.
- **Approve your drafts** (only if you tick it on the consent page): the
  tool opens the draft's page on the Board, which shows every word, and you
  press Approve there in your signed-in browser. A tool can never approve by
  itself: its token cannot act as your browser.

Your Board page lists each connected tool, with Cancel. A block or a deleted
account cancels every tool of that person. Limits: 60 calls a minute and
30 changes an hour per tool, plus the website's own daily limits. A
maintainer has none of these (`unlimited` in `src/limits.js`).

Setup: the `OAUTH_KV` KV namespace (tokens and grants, hashed by the
library), and a second route for the OAuth discovery documents at the site
root: `zyperos.com/.well-known/oauth*`.
