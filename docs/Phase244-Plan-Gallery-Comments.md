# Phase 244: signed-in comments on the gallery, and being found

The owner, 2026-12-29: "I want to bring more visitors and allow more engagement on my website. I'm thinking of enabling comments on the photos, provided the person is registered or maybe just logged in with their google account." He drew a first design in Google Cloud (a global external load balancer, a Cloud Run API, Firestore and a media bucket, all in us-west1); after the review below he chose the simpler one: "Plan the simpler design". Backlog item 2.25. Status: `PLANNED` 2026-12-29. Nothing here is built, and nothing has been created in Google Cloud.

## What changes from his first design, and why

| His first design | This plan | Why |
|---|---|---|
| Global external Application Load Balancer | **Cut** | Its forwarding rule bills around the clock: $0.025 an hour for the first five rules, about **$18.25 a month** before any traffic (Google's load balancing pricing page, stored copy of 2026-10-25). That alone is over the $15 a month the live view is held to. Firebase Hosting already fronts the site and serves the sign-in handler; the browser talks to Firestore directly. LV-13 cut a load balancer for the same reason. |
| Cloud Run API that checks tokens and moderates | **Not in the first slice** | Firestore's security rules check the Google sign-in token on every write and enforce the shape, length and rate of a comment. Moderation is the owner approving each one. A Cloud Run function returns only if spam screening is wanted (C-5). |
| Firestore `photo-comments-db` | **Kept**, as the project's first database | Firestore gives exactly one free database per project, "the first database you create (regardless of its ID)" (Firestore pricing page, checked 2026-12-29). Setup lists the databases first and uses the free one; a second database would bill from the first read. |
| Cloud Storage `radukcapture-comments-media` | **Cut**: text only | Letting strangers upload pictures makes the owner responsible for screening every one, including illegal material. Text-only comments carry none of that. |

## What visitors get

- On a picture opened in `/gallery` (and on its own page, 244.3): the approved comments, oldest first, each with the commenter's chosen name and the date. Reading needs no account and loads no third-party script.
- **Sign in to comment**, one button under the comments. Google sign-in opens in a popup (a redirect if the popup is blocked). First time, the visitor types the name to show (blank by default, not their Google name, so nobody publishes a real name by accident); 2 to 40 characters.
- A comment box, 1 to 1,000 characters of plain text. After sending, "Thanks. It will show once Raduk has read it." Their own waiting comments show to them alone, marked "waiting".
- **Delete** on each of their own comments, and **Delete my comments and sign-in** in the signed-in menu (244.1).
- A **Privacy** link on every page to `/privacy` (244.1).
- The owner's replies show under a comment, marked "Raduk".

## Design

### Pieces

| Piece | What it is |
|---|---|
| Firebase Authentication, Google provider | Sign-in only. Free to 50,000 monthly active users (Firebase pricing page, checked 2026-12-29). The email Google returns stays in Firebase Auth and is never written to Firestore or shown. |
| Firestore, us-west1, project `radukcapture` | The comments and two small documents per user. us-west1 matches the buckets and relay (*recalled* that Firestore offers it; setup confirms). |
| `cloud/comments/firestore.rules` | All of the policy below. Deployed by `cloud/comments/setup.sh`. |
| `site/public/comments.js` | Reads approved comments, and loads the sign-in code only when a visitor presses Sign in. |
| `site/public/vendor/firebase-*.js` | The Firebase web SDK bundled into the site at a pinned version, so `script-src` stays `'self'` and no Google CDN script runs on the page. |
| `site/public/admin.html`, `admin.js` | The owner's moderation page (244.2). |
| `site/public/privacy.html` | The privacy note. |

No load balancer, no Cloud Run, no bucket, no Cloud Functions in 244.0 to 244.3.

### Data

```
photos/{imageId}                     written by cloud_publish.py (the owner), read by anyone
  open: bool                         comments allowed on this picture
  title: string

photos/{imageId}/comments/{id}       one comment
  uid, name, text                    author's uid, chosen name, the text
  createdAt                          the server's time (request.time)
  status: "pending" | "approved" | "rejected"
  replyTo: id | absent               only on the owner's replies

users/{uid}                          read and written by that user and the owner only
  name                               the chosen display name
  lastAt, day, dayCount              for the rate limits
  banned: bool                       set by the owner only

config/comments                      written by the owner only
  paused: bool                       the kill switch: no new comments anywhere
```

`imageId` is the manifest's `id` (`tools/cloud_publish.py`, `YYYY-MM-DD_slug`). No email, photo URL, IP address or Google profile field is stored anywhere in Firestore.

### The rules, in words

- **Read.** Anyone may read `photos/{imageId}` and any comment whose `status` is `approved`. A query must carry `where("status", "==", "approved")` or the rules refuse it (rules are not filters). Signed-in authors may also read their own comments of any status. The owner reads everything.
- **Create a comment.** Only signed in; `uid` is the caller's; `status` is `pending`; `createdAt == request.time`; `text` is a string of 1 to 1,000 characters; `name` equals the caller's `users/{uid}.name`; no other fields (`keys().hasOnly(...)`); the picture's `photos/{imageId}` exists with `open == true`; `config/comments.paused` is not true; the caller is not banned.
- **Rate.** A comment is created in one batched write with an update to `users/{uid}` that sets `lastAt = request.time` and bumps `dayCount`. The rules compare the document before and after the batch (`get` and `getAfter`): at least 60 s since `lastAt`, and at most 20 comments a UTC day (*proposed* figures). This is the usual Firestore pattern for rate limits (*inferred*; its exact rule text is proven by 244.0's tests, not assumed).
- **Change.** Authors cannot edit a comment, only delete it. Only the owner sets `status`, writes `banned`, writes `photos/*` and `config/*`, and writes replies (created `approved`).
- **Delete.** Authors delete their own comments and their `users/{uid}`; the owner deletes anything.
- **The owner** is one uid, written into the rules at deploy time from `OWNER_UID` in the gitignored `site.env` (phase 236's rule that nothing in the repository names a project or person). A uid is not a secret, but this keeps the repository usable for anyone's own site.

### Sign-in on our own domain

The SDK's `authDomain` is `radukcapture.com`, not the `firebaseapp.com` address, so the sign-in helper runs on the site's own origin. Firebase recommends this for sites on Firebase Hosting with a custom domain, because browsers that block third-party storage break the cross-site helper (Firebase "redirect best practices", checked 2026-12-29). It needs `https://radukcapture.com/__/auth/handler` added to the OAuth client's authorized redirect URIs, and `radukcapture.com` in Firebase Auth's authorized domains. It also means the popup frame is `'self'`.

### The Content-Security-Policy

Today (`site/firebase.json`, one policy for `**`):
`default-src 'self'; img-src 'self' blob: https://storage.googleapis.com; media-src https://storage.googleapis.com; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; connect-src 'self' https://*.run.app wss://*.run.app https://storage.googleapis.com; base-uri 'none'; form-action 'none'; frame-ancestors 'none'`
(`deploy.sh` swaps the `*.run.app` pair for the one relay's origin in its staging copy.)

Added, and nothing else:

| Directive | Added | For |
|---|---|---|
| `connect-src` | `https://firestore.googleapis.com https://identitytoolkit.googleapis.com https://securetoken.googleapis.com` | Firestore reads and writes; sign-in; token refresh |
| `script-src` | `https://apis.google.com` | The Auth SDK loads Google's iframe helper for the popup (*recalled*; 244.1's test removes it if the popup works without) |
| `frame-src` | `'self' https://accounts.google.com` | The sign-in helper on our domain, and Google's account chooser if the SDK frames it (*inferred*; tested) |
| `img-src` | nothing | No profile pictures are shown |

Also:
- **`object-src 'none'`** is added (it falls back to `default-src 'self'` today; explicit is better).
- **A second header block for `/__/auth/**`** with the looser policy the sign-in handler page needs (its scripts and frames), because the `**` policy would otherwise apply to it and could break sign-in (*inferred*; 244.1 finds the exact list by testing with the policy in report-only mode first).
- **App Check, if chosen (C-4)**, adds `https://firebaseappcheck.googleapis.com` to `connect-src`, and `https://www.google.com https://www.gstatic.com` to `script-src` and `https://www.google.com` to `frame-src` for reCAPTCHA. Only then.
- **`Referrer-Policy: no-referrer` stays.** So the Firebase web API key is restricted by API (Identity Toolkit, Token Service, Firestore, App Check), not by HTTP referrer: a referrer restriction would fail with no referrer sent (*inferred*). Firebase web keys are not secrets; the rules are the guard.
- `deploy.sh`'s staging rewrite keeps working: it touches only the `*.run.app` pair.

### What visitors who never sign in get

Nothing new runs for them. `comments.js` reads approved comments through Firestore's REST endpoint with a plain `fetch` (an unauthenticated request the rules judge as signed out; *recalled*), so the page sets no cookie, uses no local storage and loads no Google script until someone presses Sign in. The SDK, with the IndexedDB it uses to keep a sign-in, loads only then. This keeps PX6 whole for every visitor who does not comment (C-1).

### Moderation: a page the owner can find (his rule)

The owner asked that features he will use later have a persistent, discoverable way in, not a command to remember. So:

- **`/admin`**, a page on the site. Anyone can load the file; only the owner's uid can read pending comments or write anything, so to anyone else it shows "Sign in as the site's owner" and nothing more.
- **A way to it from every page**: when the owner is signed in, the site header shows **Comments (n waiting)**, linking to `/admin`. The home page footer has a small **Owner sign-in** link, so he never needs the address.
- On `/admin`: the waiting comments, newest first, each with the picture's thumbnail and title, the name, the text and the time, and **Approve**, **Reject**, **Reply**, **Ban this commenter**. A list of approved comments with **Remove**. A switch, **Pause all comments**, which sets `config/comments.paused`. A per-picture **Comments on/off**.
- **Leoben** gets a chat route, "show waiting comments" / "approve …", only as a later item in the Leoben repository (C-6). The site page is the one that ships.
- **No alerts by default.** He turned down Discord alerts for the gallery (2026-12-27); the waiting count on the header is the signal. An email or Leoben notice is C-6.

### Privacy note (`/privacy`)

Short, in plain words:
- What is stored when you comment: a random account number from Google sign-in, the name you chose, your comments and when you wrote them. Google keeps the email address it uses to sign you in; this site never shows it and does not store it in its database.
- What is shown: your chosen name, your approved comments and their dates.
- Nothing is stored for visitors who do not sign in. No analytics, no ads, no tracking.
- How to delete: **Delete my comments and sign-in** when signed in removes your comments, your name and your sign-in record. Or contact the owner (address: C-7).
- Comments are read by the owner before they show; he may decline any.
- Where it is kept: Google Cloud, in the United States (Oregon region).

### Google's consent screen

Google sign-in needs an OAuth consent screen, which shows commenters an app name and a **support email** (*recalled*). That address is public to every commenter, so it should not be his own personal address (C-7). Setting the consent screen and enabling the Google provider are console steps that are his.

## Being found (244.3)

Comments keep the visitors he has; they do not bring new ones. These do:

- **A page per picture**, `radukcapture.com/gallery/<id>`, generated by `deploy.sh` from the gallery manifest at deploy time: the title, the web-size picture, the caption table, the comments, a canonical address, Open Graph and Twitter card tags (so a shared link shows the picture), and schema.org `ImageObject` JSON-LD (creator "Raduk", the date, "Anthem, AZ" as text only, no `geo`). Static HTML, because link previews do not run JavaScript. A Hosting rewrite sends `/gallery/<id>` pictures published since the last deploy to `gallery.html`, which opens that picture, so a new picture works before a redeploy, just without the preview tags.
- **`sitemap.xml` and `robots.txt`**, generated the same way. `/admin` is `noindex` and disallowed.
- **`cloud_publish.py gallery`** ends by printing the picture's page address and "redeploy the site to index it" (C-3).
- **Image metadata**: today every gallery copy is re-encoded with no metadata. Google Images reads the IPTC creator, credit and copyright fields (*recalled*). Adding only those three ("Raduk", "RadukCapture", "© Raduk") would help, while the publish's existing stop on any GPS or site field stays (C-2).
- **Links in, which are his to post**: each AstroBin image's description links to its page on radukcapture.com; YouTube descriptions link to `radukcapture.com/gallery`; the AstroBin profile (app.astrobin.com/u/Raduk) and the "Raduk's IRL Adventures" channel link to the home page. The plan drafts the text; posting is his.
- **Google Search Console**: verify `radukcapture.com` with a DNS TXT record at Cloudflare and submit the sitemap. His step, in his Google account.
- The home page already links to AstroBin, YouTube and GitHub; the gallery footer gains the YouTube link.

**No site coordinates anywhere**: per-image pages, JSON-LD, sitemap, Open Graph tags and image metadata carry "Anthem, AZ" at most. 244.3's generator test fails on anything shaped like a coordinate.

## Cost

| Item | Figure | Source |
|---|---|---|
| Firebase Auth, Google sign-in | Free to 50,000 monthly active users | Firebase pricing page, checked 2026-12-29 |
| Firestore free quota | 50,000 reads, 20,000 writes and 20,000 deletes a day; 1 GiB stored; 10 GiB out a month; one free database per project | Firestore quotas and pricing pages, checked 2026-12-29 |
| Firestore past the free quota | A few cents per 100,000 reads | *recalled*; read before 244.0 deploys |
| Firebase Hosting | 360 MB a day of transfer free, then $0.15 per GB on Blaze; 10 GB stored | Firebase pricing page, checked 2026-12-29 |
| reCAPTCHA (only if App Check, C-4) | 10,000 assessments a month free, per organization | reCAPTCHA tier comparison, checked 2026-12-29 |
| Global load balancer (cut) | $0.025 an hour, about $18.25 a month, before traffic | Load balancing pricing page, stored copy 2026-10-25 |
| Cloud Run, Cloud Functions, bucket | None in this phase | — |

**What a month might cost** *(inferred)*: a busy month of 1,000 picture views a day, each reading ten comments, is about 10,000 reads a day, a fifth of the free quota. Fifty comments a month is a rounding error against 20,000 writes a day. The SDK (on the order of 100 KB compressed, *inferred*) loads only for people who sign in. **Expected cost: $0.**

**Guards**: the rules bound every write (length, 60 s, 20 a day, signed in, approval); the existing $15 project alert budget emails him; **Pause all comments** stops new comments in one click; reads per view are bounded by fetching comments only when a picture is opened, 50 at most. The Cloud Run spend cap does not cover Firestore (spend caps cover Cloud Run, live view spec 9.1), so the alert budget is the only money guard here, and the risk it covers is a scraper reading approved comments, not spam. If reads ever approach the free quota, C-4 (App Check) or a static copy of approved comments in the gallery bucket closes it.

## Stages

| Stage | What | Venue |
|---|---|---|
| **244.0** | `cloud/comments/`: `firestore.rules`, `firestore.indexes.json` (the approved-by-time index), `setup.sh` (enable the Identity Toolkit and Firestore APIs; list databases and create one in us-west1 only if none; deploy rules and indexes with `OWNER_UID` filled in from `site.env`; print the console steps that are his), `README.md`. The rules tests below. No site change. | bench (emulator) |
| **244.1** | `comments.js` on `/gallery`; the bundled SDK; sign-in on our domain; the name prompt; delete own and delete all; `/privacy`; the CSP changes, tried first as `Content-Security-Policy-Report-Only`; `cloud_publish.py` writes `photos/{id}` with `open: true`. | bench (emulators + Playwright), then the site |
| **244.2** | `/admin`; the header's **Comments (n waiting)**; the footer's **Owner sign-in**; approve, reject, reply, ban, pause, per-picture on/off. | bench, then the site |
| **244.3** | Per-image pages, `sitemap.xml`, `robots.txt`, the rewrite, Open Graph and JSON-LD; the publish's closing line; IPTC creator fields if C-2 says so; the YouTube link in the gallery footer; drafted AstroBin and YouTube description text for him. | bench, then the site |
| 244.4 | *Only if wanted:* App Check with reCAPTCHA (C-4), or spam screening in a Cloud Run function (C-5). | — |

244.3 does not depend on 244.0 to 244.2 and can go first.

## Tests

- **`cloud/comments/test/rules.test.js`** (Node, `@firebase/rules-unit-testing` against the Firestore emulator, beside the relay's tests in CI; the emulator needs Java on the runner). Each must pass:
  - signed out: reads an approved comment; is refused a pending one; is refused a query without the status filter; is refused any write;
  - signed in: creates a pending comment; is refused `status: "approved"`, an `email` field, any extra field, 0 or 1,001 characters, another uid, a name not matching `users/{uid}.name`, a picture with no `photos/{id}` or with `open: false`, a second comment inside 60 s, a 21st in a day, while banned, while paused;
  - an author cannot edit text or status, can delete their own, cannot delete another's, cannot read another user's `users/` document;
  - the owner approves, rejects, replies (created approved), bans, pauses, deletes anything; a non-owner cannot do any of those.
- **`site/test/comments.spec.js`** (Playwright, Auth and Firestore emulators, the page served with the real CSP): sign in, set a name, comment, see it "waiting"; approve it as the owner on `/admin`; see it as a signed-out visitor; delete it. **Zero CSP violations** (a `securitypolicyviolation` listener). A comment of `<img src=x onerror=alert(1)>` renders as text. The test user's email never appears in the page. A signed-out visit to `/gallery` makes no request to any Google host but `firestore.googleapis.com` and `storage.googleapis.com`, and leaves cookies and storage empty.
- **`tools/site_check.py`** (Python, CI): the CSP in `site/firebase.json` holds exactly the listed origins, no wildcard but the relay pair `deploy.sh` replaces, `object-src 'none'`, `frame-ancestors 'none'`; the `/__/auth/**` block exists; `/admin` is `noindex`.
- **`site/gen_pages.py --self-test`** (244.3): titles escaped; canonical addresses; valid sitemap XML; no coordinate-shaped text (decimal degrees, degrees-minutes, `geo` keys) in any generated file; JSON-LD parses.
- **`cloud_publish.py --self-test`**, extended: the `photos/{id}` write, and (C-2) only the three IPTC fields, with the GPS stop still failing on a planted GPS field.

## Acceptance

- The four test sets pass in CI.
- On radukcapture.com: the owner signs in with a second Google account, comments on a picture, sees it waiting; approves it from `/admin`, reached from the header link; sees it in a private window with no sign-in; deletes it as the commenter with **Delete my comments and sign-in**, and Firebase Auth's user list no longer has that account.
- The browser console on `/gallery`, `/live`, `/admin` and `/privacy` shows no CSP violation, and `/live` still streams.
- A picture's page shows its preview when its link is pasted into a chat app; Search Console reads the sitemap.
- The billing report for the first month shows Firestore and Auth at $0.

## Open decisions

| # | Decision | Options | Pick |
|---|---|---|---|
| C-1 | PX6 ("nothing about visitors is kept; no accounts") and the live view spec's "no accounts, no forms" for the site | (a) amend both: the gallery may have opt-in Google sign-in for commenters only; nothing loads or is kept for anyone who does not sign in; `/live` and the LAN guest page stay account-free; (b) keep PX6 as is and drop comments | **(a).** His ask needs it, and lazy loading keeps every non-commenter exactly where PX6 puts them. The PRD and spec are amended when he answers, not before |
| C-2 | Creator metadata in gallery images | (a) IPTC creator, credit and copyright only, GPS stop kept; (b) no metadata, as today | **(a).** Helps Google Images credit him; nothing that locates the site |
| C-3 | How new pictures get their own page | (a) generated at deploy, with the rewrite as a fallback and a reminder from the publish; (b) the publish also redeploys the site from Elminster; (c) client-side only | **(a).** No Firebase CLI needed on Elminster; previews work after the next deploy; (c) gives no link previews |
| C-4 | App Check (reCAPTCHA) on Firestore | (a) off at launch, watch read counts; (b) on, which loads Google's reCAPTCHA script for every gallery visitor | **(a).** Writes are already gated by sign-in, rules and approval; enforcing App Check would put a Google script and its cookies on every visit, against PX6 |
| C-5 | Automatic spam screening | (a) none: he approves each comment; (b) a Cloud Run function screens new comments | **(a)** until waiting comments are more than he wants to read (say 20 a week) |
| C-6 | Notice of waiting comments | (a) the header count only; (b) also a Leoben chat route and notice (Leoben repository); (c) email | **(a)**, with (b) as a later Leoben item. He turned down alerts for the gallery |
| C-7 | The public contact on the consent screen and privacy note | (a) a new address for the site only; (b) his personal address | **(a).** Every commenter sees it |
| C-8 | Replies by visitors to other comments | (a) none at first: comments plus his own replies; (b) one level of visitor replies, moderated the same way | **(a).** Less to moderate; easy to add |
| C-9 | Rate figures | 60 s between comments and 20 a day per account | **As proposed**, changed in one rules line |

## Not here

- Picture or file uploads in comments (cut on purpose).
- Sign-in methods other than Google; accounts with passwords.
- Comments on `/live` or the LAN guest page.
- Likes, ratings, or a comment count on the grid.
