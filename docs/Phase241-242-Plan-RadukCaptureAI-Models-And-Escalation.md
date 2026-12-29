# Phases 241 and 242 plan: RadukCaptureAI, the model you choose, and escalation

The owner, 2026-12-29: "We should add a phase that allows a user to change to
different Models in preferences. There should be an option even to use Claude
as the model. To that point, lets build an escalation feature as an option.
Meaning if you select it in preferences then the MCP server will decide if the
question asked to the AI is outside of what the local model can reasonably
handle and will then escalate it to the model that the user has set in
preferences. If no escalation model is set; then the AI will respond with the
message that it can't help, but escalation model setup is available."

Status: `PLANNED` 2026-12-29, proposed, not queued (backlog 4.7 and 4.8). All eight
design decisions are settled ([Decisions](#decisions)).
Planning only; no code yet. **Phase 241** is the model choice: the rename, the
provider layer, the PREFS section and the Claude setup. **Phase 242** is
escalation: when the local model fails out, the chosen model answers, then
says how the local model could have answered, and that becomes a GitHub
issue.

## The owner's answers, 2026-12-29

Six design questions were put to him with a pick for each. His answers, which
win over the picks where they differ:

1. **Trigger and review.** "the local model already fails out. So when that
   happens, it becomes an escalation. The escalation then is reviewed by the
   subscription model and answers the question. It also judges how the local
   model could have answered the question, and then opens an issue in the
   RadukCapture github repo. This could be particularlly useful when we have
   more users, so that we gain more context from others to improve the local
   model"
2. **What leaves the machine:** the question and a scrubbed context, with no
   coordinates, keys or file paths, and a preview of exactly what is sent.
   "Agreed"
3. **Cost:** "API is one option and yes allow for the setting of limits.
   Before you move on this feature, tell me how I need to set this up with
   Claude and what those costs mean." (Answered in the main channel the same
   day; written down in [Setting up Claude](#setting-up-claude-and-what-it-costs).)
4. **Models:** local models, Claude, and any OpenAI-compatible endpoint, keys
   in Windows Credential Manager. "Agreed"
5. **An escalated model answers only.** It never moves the mount, the
   focuser, the heaters or anything else. "Agreed"
6. **Where it lives:** "No, Leoben is on Elminster. This is all for Star
   Machine and Star Scope the local AI that is already on Star Machine that
   answers questions today." So everything here is in RadukCapture on
   StarMachine, not in Leoben.
7. **The name:** "RadukCaptureAI".
8. **Issues without a token:** "local draft if you don't have the key". With
   a GitHub token configured the issue is opened automatically; without one,
   it is written as a local draft. **Decided**, not open.

## How it is wired today (master f0253c4)

- **The chat panel** (`src/gui/AIChatPanel.h`, phase 50) sends each question
  through `src/core/AIAssistant.h` over WinHTTP to Ollama at
  `localhost:11434/api/chat`, streaming. The model is hard-coded:
  `"llama3.2:3b"` in `BuildRequestBody` (`AIAssistant.h:108`). The panel's
  greeting and its answers say "RadukScope".
- **The prompt** is built by `src/core/AIContextBuilder.h`: persona
  ("You are RadukScope"), the rig, a scope rule, the help file's relevant
  sections (budget 8,000 characters, about 2,000 tokens), the project's notes
  and session logs, and the session state. Whether a question touches safety
  is decided in code (`LooksLikeSafety`), not by the model.
- **The advisory loop** (`src/core/AdvisoryLoop.h`, phase 12b) asks the same
  Ollama for one line of unprompted advice, never while recording.
- **The object panel's facts** (`core/FactWorker.h`, `OllamaTransport.h`,
  phase 214.0) are the only AI path whose model is a setting: rig.ini
  `[Rig] FactModel`, default `llama3.2:3b`.
- **No MCP server is in the chat path.** The one MCP server in the repository,
  `tools/focus_mcp.py`, is a read-only focus history server for Claude Code.
  The owner's "the MCP server will decide" therefore becomes a router inside
  RadukCapture (242.4), not a separate server. Nothing is lost by that: the
  decision is the same, and it stays on StarMachine.
- **REPORT** (phase 171) already redacts the site and secrets before anything
  leaves the PC (`core/ProblemReport.h`: `SecretKey`, `RedactIni`,
  `SiteLine`), and keeps an outbox for sends that failed
  (`core/ReportOutbox.h`). The scrub (242.2) and the issue outbox (242.5)
  build on both.
- **Secrets** already have a pattern: the live view token lives only in
  Windows Credential Manager (`net/LiveCredential.h`, phase 236), entered in
  PREFS > LIVE STREAMING masked, with SHOW and CLEAR, and the emulator build
  cannot include the header.
- **Offline** is `core/NetPolicy.h` (phase 151): rig.ini `Offline=1` means
  nothing on the internet is tried, and LAN hosts (Ollama, Leoben) are never
  gated.

### How the local model "fails out" today

Read from the code, not yet observed on StarMachine. Five ways:

| # | Failure | What the owner sees | Where |
|---|---|---|---|
| F1 | **Out of scope.** The model is told to reply with one exact sentence and nothing else: "I only cover RadukCapture and this rig. I can't help with that - try the target's profile, or the help file (press ?)." Out of scope is buying or comparing equipment, what to image tonight, exposure or gain for a target, image processing, astronomy facts, and hardware not in the rig | That sentence, as an ordinary answer | `AIContextBuilder.h:640-664` |
| F2 | **Ollama not reachable.** No connection, send failed, no response | "Error: Cannot connect to Ollama..." or "Request send failed - is Ollama running?" | `AIAssistant.h` `StreamThread` |
| F3 | **Ollama answered an error** (HTTP 400 and up), such as the model not pulled, or the CUDA "kernel image is invalid" crash on the RTX 2060 | "Error: Ollama returned HTTP 500: ..." | `AIAssistant.h`, the status check |
| F4 | **Nothing came back.** The stream gave no tokens for 120 s, or a read failed part way | **Nothing.** Both paths fire `OnDone`, not `OnError`, so the panel ends the answer with whatever arrived, possibly empty, and says nothing | `AIAssistant.h`, the read loop's `break`s |
| F5 | **Unsure.** The prompt says "If unsure, say so" and "If you need [a number] you do not have, say so" | Free wording from the model, not detectable by an exact match | `AIContextBuilder.h:605, 663` |

F1 is the clean trigger: the app wrote the sentence, so it can recognise it.
F2 and F3 are typed errors. F4 is a bug in its own right and is fixed in
241.1 whether or not escalation is ever turned on. F5 is the hard one
([AI-2](#decisions)).

## Phase 241: the model you choose

### 241.0 The rename to RadukCaptureAI

- Every place the user reads the assistant's name says **RadukCaptureAI**: the
  panel's title, its greeting and answer label, the persona line in the
  prompt ("You are RadukCaptureAI, the assistant built into RadukCapture"),
  the object panel's mention, the Help, the wiki's
  [AI-Assistant](../wiki/AI-Assistant.md) page, tooltips and the command
  palette.
- No behaviour changes. `docs/phase-history/` keeps the old name where it
  records what happened.
- **Done when** a bench check finds no "RadukScope" or "RadukCapture AI" in
  `src/`, `RadukCapture-Help.md` or `wiki/` outside history, `ai_context_facts`
  passes with the new persona line, and the panel's greeting reads
  "RadukCaptureAI ready".

### 241.1 One provider layer, and the model as a setting

- **`core/ai/Provider.h`**: one interface for every model, streaming and
  cancellable, the way `AIAssistant` is today. Three backends:
  - **Ollama** (today's code, moved behind the interface), host and model
    from settings: this PC by default, or another PC on the home network;
  - **OpenAI-compatible** (`/v1/chat/completions`, streamed), for any server
    that speaks it, local or not (LM Studio, llama.cpp's server, a hosted
    service), with an optional key;
  - **Claude** (Anthropic's Messages API, `POST /v1/messages`, streamed).
    There is no official C++ SDK, so it is raw HTTPS over WinHTTP, the way
    the rest of the app talks to the internet; the request and the stream's
    parser are pure functions, tested with recorded streams. It handles the
    API's `refusal` stop reason (the model declined) and its error types by
    name, and reads the token counts from the response's `usage`.
- **Every answer ends in a typed outcome**: answered, refused by scope (F1),
  could not reach (F2), server error (F3), empty or cut off (F4), cancelled,
  or declined by the provider. F4 becomes an error with a message: "No answer
  came back from the local model (waited 120 s)". That alone fixes the panel
  that ends in silence.
- **The model is a setting.** `AIAssistant.h`'s hard-coded name goes. Phase
  152.1's `AiPreferredHost`/`AiPreferredModel` and the fallback fold into this
  layer; 152's written check (152.0) still decides how far the local model's
  scope may widen.
- **The advisory loop and the facts worker stay local.** They run unattended
  and often; neither ever escalates.
- **Done when** bench tests parse recorded streams from all three backends
  (tokens, the end, an error body, a stream cut part way, Claude's `refusal`
  and `usage`), the typed outcome is right for each of F1 to F4, and the chat
  panel answers through Ollama exactly as before in the emulator.

### 241.2 PREFS > RADUKCAPTUREAI

A section in PREFS, laid out like LIVE STREAMING, so it is found the same way
and remembered by being there, not by a key to recall:

- **Local model:** host (default this PC) and a model picked from the list
  that host reports (Ollama's `/api/tags`), with the one in use shown.
- **Escalation:** Off by default. When on: the provider (Claude,
  OpenAI-compatible endpoint, or another Ollama host), the model (for Claude,
  picked from the Models API's list, `GET /v1/models`, so new models appear
  without a new build), the key (masked, SHOW while typing, CLEAR to forget),
  the monthly limit in dollars, and TEST, which sends one short question and
  shows the reply, the tokens and the cost.
- **Issues:** an optional GitHub token, masked the same way, and the
  repository issues go to (default `RadukIRL/RadukCapture`).
- **The way in from the panel:** the AI panel's header always says which model
  answers ("llama3.2:3b on this PC") and carries a SETTINGS button that opens
  this section; the command palette has "RadukCaptureAI settings".
- **Where things are kept:** the settings in a local `ai.ini` beside
  `live_streaming.ini`; each key and the GitHub token only in Windows
  Credential Manager (`RadukCapture/AI/<provider>`, `RadukCapture/AI/github`),
  never in an ini, a profile, a log, telemetry.db, a REPORT bundle or the
  repository. The emulator build has no path to a stored key, as for the live
  view token (LV-10); it tests with a fake provider (242.6).
- **Done when** the PREFS scenario sets a fake provider, saves, reopens and
  reads the settings back, the key box is empty after SAVE and shows only
  that a key is stored, and a bench test finds no key in `ai.ini` or the log.

### 241.3 Setting up Claude, written into the Help and the wiki

The steps and costs in the next section, in the Help beside PREFS >
RADUKCAPTUREAI and on the wiki's AI page, with the price table dated, so a
reader can see when it was last checked.

## Setting up Claude, and what it costs

Told to the owner in the main channel on 2026-12-29; restated here so it is
kept.

1. **A Claude subscription cannot power the app.** The API is a separate
   product, a Claude Console account at `platform.claude.com`, billed per
   token. Anthropic's terms do not let a subscription be used by third-party
   software *(recalled)*.
2. **In the Console:** add prepaid credits; make a workspace for RadukCapture
   and set its monthly spend limit there *(recalled: confirm the setting's
   name and place when 241.3 is written)*; create an API key in that
   workspace.
3. **In RadukCapture:** paste the key once into PREFS > RADUKCAPTUREAI. It
   goes into Windows Credential Manager. Set the app's own monthly limit
   (242.3). The Console's limit is the backstop if the app's ever fails.

**Prices**, per million tokens, read in and written out (Anthropic's list as
cached on 2026-12-10, checked against it 2026-12-29):

| Model | In | Out |
|---|---|---|
| Claude Haiku 5.5 | $0.10 | $0.50 |
| Claude Sonnet 5.6 | $2 | $10 |
| Claude Opus 5.6 | $4 | $20 |

**What an escalation costs** *(inferred; 242.2's preview measures the real
size)*. Today's local prompt is about 2,000 tokens of help sections plus notes,
logs and session state, so an escalation is about 3,000 to 6,000 tokens in.
The answer is perhaps 1,000 to 1,500 tokens out, and on Opus 5.6 and Sonnet
5.6 the model always thinks first, which is billed as output. The judgement
and issue step (242.5) about doubles it.

| Model | One escalation, with the judgement | 100 a month |
|---|---|---|
| Haiku 5.5 | about $0.001 to $0.003 | under $0.50 |
| Sonnet 5.6 | about $0.03 to $0.05 | about $3 to $5 |
| Opus 5.6 | about $0.06 to $0.10 | about $6 to $10 |

Two more facts that bear on the choice: Opus 5.6 needs the account's 30-day
data retention (the default for a Console account), and Haiku 5.5 has no
server-side fallback when it declines. Which model is used is the owner's
choice in PREFS; the list shows each one's estimated cost per escalation
beside it.

## Phase 242: escalation

### 242.0 Recognising a fail-out

- **`core/ai/FailOut.h`**, pure: given the question, the typed outcome and
  the answer text, returns whether the local model failed out and why.
- **Counts from the start:** F1 (the scope sentence, matched after
  normalising case, quotes, dashes and spaces, and also when the model adds a
  few words around it), F2, F3 and F4.
- **F5, unsure, is logged and not acted on** until a set of real answers shows
  the phrases can be told apart from good answers ([AI-2](#decisions)).
  Each candidate is written to the log as `[AI] unsure (not escalated): ...`.
- **Safety questions never fail out to the network by wording alone.** A
  question `LooksLikeSafety` keeps its forced safety section locally. If it
  still fails out (F2 to F4), it may escalate, with the same safety section
  forced in the escalated prompt.
- **Done when** `tests/ai_failout.cpp` passes on recorded replies: the
  sentence exact and with a few added words, a good answer that quotes
  "I can't" in passing (not a fail-out), each transport error, an empty and a
  cut-off stream, and a set of unsure replies marked logged-only.

### 242.1 When escalation is not set up

When the local model fails out and escalation is off or not configured, the
panel shows the local reply, or the error, and then:

> RadukCaptureAI can't help with this one. Escalation to a larger model is
> available: set it up in PREFS > RADUKCAPTUREAI.

with SETTINGS beside it. Offline (`Offline=1`, or no internet as `NetPolicy`
detects it), it says escalation is configured but offline, instead.

**Done when** the emulator scenario asks an out-of-scope question with
escalation off and finds the line and the button.

### 242.2 The scrub, and the preview

- **`core/ai/Scrub.h`**, pure, builds what is sent: the question, the local
  model's reply, the session state, and the reference sections the local
  prompt used. It reuses REPORT's redaction and adds:
  - **no coordinates**: latitude, longitude, elevation, and the mount's
    altitude and azimuth (the town, Anthem, AZ, which the owner allows on the
    website, may stay);
  - **no keys or tokens**: anything `SecretKey` matches, anything shaped like
    an API key or a bearer token, the Dash token, the live view token;
  - **no file paths**: drive letters, UNC paths, user and machine names,
    `D:\RadukCapture` and the data root;
  - **no network addresses**: IPs, Leoben's address, host names on the LAN.
- **The preview** opens before each send: the exact text, its size in tokens
  (estimated, then the real count after), the estimated cost, the model it
  goes to, and SEND and CANCEL. Every time, by default
  ([AI-3](#decisions)).
- **Done when** `tests/ai_scrub.cpp` plants one of each kind of secret,
  coordinate, path and address in the session state, the logs and the
  question, and none survives; and the scenario shows the preview with the
  text that will be sent.

### 242.3 The cost guard

- **Per answer:** the cost under each escalated answer, from the response's
  real token counts and the price table (thinking counted as output).
- **Per month:** a ledger in `telemetry.db` (`ai_escalation`: when, provider,
  model, tokens in and out, cost, outcome, issue number or draft). Month to
  date is shown in PREFS and the panel's header.
- **The limit:** once this month's total reaches the limit, escalation stops
  and the panel says so, with the total and the limit. A question that would
  pass the limit by its own estimate is not sent. The price table is editable
  in `ai.ini`, so a price change is a setting, not a build.
- **Done when** a bench test runs a month of fake escalations past the limit
  and the next is refused with the right message, and the ledger's totals
  match the per-answer costs.

### 242.4 The router

On a fail-out with escalation on, inside RadukCapture on StarMachine:

1. The scrubbed request is built and the preview shown.
2. On SEND, it goes to the chosen provider, streaming into the panel, the
   answer labelled "Answered by Claude Sonnet 5.6 (escalated), $0.03".
3. **Answer only.** No tool definitions are sent, the response is read as text
   only, and the router has no reference to the camera, mount, focuser,
   heaters or capture, the shape `AdvisoryLoop` already has. This extends
   backlog 4.6's bench test: no assistant path, local or escalated, reaches a
   hardware command.
4. **The escalated prompt** keeps the forced safety section and the family
   rule, and lifts the local scope rule, because the local rule exists for a
   3B model's limits ([AI-4](#decisions)).
5. **Recording:** a question asked during a recording may escalate (it is
   network, not the capture PC's CPU); the judgement and issue (242.5) wait
   until the recording ends.
6. **Offline** or over the limit: no send, and the panel says which.
7. If Ollama itself is down (F2, F3), the question escalates the same way,
   with nothing to judge ([AI-1](#decisions)).

**Done when** the emulator scenario (242.6) runs the whole path with a fake
provider, and the bench test for hardware paths passes.

### 242.5 The judgement, and the issue

- **After the answer is shown**, one more request to the same model: given the
  question, the local reply, the escalated answer and the reference sections
  the local model had, say how the local model could have answered. The reply
  is structured: a category (a reference section was missing, the scope rule
  was too narrow, a number was not in the session state, the question needs a
  bigger model), the fix in a sentence or two, and the help section or prompt
  line it concerns.
- **The issue:** title from the question, label `ai-escalation`, and a body
  with the scrubbed question, the local reply, the escalated answer, the
  judgement, the model and the app's version. The scrub runs again over the
  whole body. **RadukIRL/RadukCapture is public, so every issue is public**;
  nothing goes in that the preview did not show, apart from the model's own
  answer and judgement.
- **With a GitHub token** (a fine-grained token limited to this repository,
  Issues read and write, in Credential Manager): opened automatically through
  `POST /repos/{owner}/{repo}/issues`; the panel shows its number.
- **Without one:** a local draft, `<data root>\ai_issues\<stamp>.md`, listed
  in the panel under DRAFTS, each with OPEN ON GITHUB (the new-issue page with
  the title and body filled in) and DELETE. The owner's decision.
- **Failed sends** keep their draft and retry like REPORT's outbox.
- **Repeats:** the same question pattern within 30 days comments on the open
  issue instead of opening another ([AI-7](#decisions)).
- **Done when** a bench test builds the issue body from a fake exchange with
  planted secrets and none survives, the draft path writes the file when no
  token is set, and one real issue is opened from StarMachine.

### 242.6 Tests, scenarios and acceptance

- **Bench** (in `tests/run-tests.ps1`): `ai_provider_streams` (241.1),
  `ai_failout` (242.0), `ai_scrub` (242.2), `ai_cost` (242.3),
  `ai_issue_body` (242.5), the rename check (241.0), and backlog 4.6's
  hardware-path test extended to the escalated path.
- **Emulator scenarios**, with a fake provider in the emulator build that
  answers from a script, so CI needs no key and no network:
  - `ai-escalation-off.scn`: an out-of-scope question, the not-set-up line
    and SETTINGS;
  - `ai-escalation.scn`: the same question with the fake provider on: the
    preview, the labelled answer, the cost line, a draft issue written;
  - `ai-prefs.scn`: 241.2's settings saved and read back;
  - `ai-ollama-down.scn`: Ollama stopped, the question escalates (AI-1).
- **On StarMachine** (clear-night items, indoors): one escalation with the
  owner's real Claude key, its cost matching the Console's usage; one issue
  opened with his token; one with the token cleared, written as a draft; the
  limit reached on a deliberately low cap.

**Phase 242 is accepted** when all of that passes and a week of real use shows
no escalation with a coordinate, key, path or address in what was sent
(checked from the ledger and the issues).

## Decisions

The owner, 2026-12-29, on the seven choices below: "Merge, use the picks". Each is
decided as picked, except AI-5, which he corrected the same day.

| # | Decision | Options | Decided |
|---|---|---|---|
| AI-1 | Ollama down or erroring (F2, F3) | (a) escalate the question, with no judgement or issue since the local model never answered; (b) show the error only | **(a).** He still gets an answer, and an issue about a stopped server would teach the local model nothing |
| AI-2 | Unsure answers (F5) | (a) logged only until real answers show the phrases are reliable, then acted on; (b) escalate on them from the start | **(a).** A false match costs money and a public issue; the log shows how often they happen first |
| AI-3 | The preview | (a) every time, with a PREFS tick "Send without preview" off by default; (b) once per session; (c) never | **(a).** It is the one place he sees what leaves the PC |
| AI-4 | The escalated model's scope | (a) the safety section and family rule kept, the local scope rule lifted; (b) the same scope as the local model | **(a).** Lifting it is the point; the scope rule exists because a 3B model guessed exposures wrong |
| AI-5 | Where it sits in the order | (a) in the backlog in its normal order, with no date gate; (b) held until after the February oppositions | **(a), the owner's correction 2026-12-29:** "for number 5 it really just should be in the backlog. not sure why you are stuck on that date. We have a lot of time between now and then" |
| AI-6 | The judgement | (a) a second request after the answer is shown; (b) folded into the answer's request | **(a).** He is not kept waiting, and it can wait for a recording to end |
| AI-7 | Repeated questions | (a) comment on the open issue with the same pattern; (b) a new issue each time | **(a).** Keeps the repository's issues readable once others use it |
| AI-8 | Issues without a token | Auto-open with a token; local draft without one | The owner, 2026-12-29: "local draft if you don't have the key" |

## Versioning

Every PR bumps PATCH; the PR that completes each phase bumps MINOR
([`ROADMAP-Next.md`](ROADMAP-Next.md#next-in-order)).
