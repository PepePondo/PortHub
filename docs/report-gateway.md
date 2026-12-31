# Report gateway: plan

A small service that takes reports players chose to send, so they don't need a GitHub account. This covers FGE-028, FGE-029 and the rest of FGE-031. **All four steps are done; it's on since PortHub 0.5.1 (2026-12-25):** the service is in
`tools/gateway`, the real one runs at `https://reports.needsome.space`, the trial is switched off, and releases of PortHub can send to it. Prices and limits were read from Cloudflare's and GitHub's own pages on 2026-12-24.

## Proposal

```
PortHub --HTTPS--> Worker: checks, cleans, stores --> D1 database
                                                        |  every 10 minutes
                                       problem reports  +--> GitHub App --> one issue per problem, private repository
                                       "how it runs"    +--> waits for a maintainer --> community.json
```

- **Host:** a Cloudflare Worker with its D1 database, on the free plan, at a free `workers.dev` address.
- **GitHub:** a GitHub App of our own with one permission (Issues, read and write), installed on one repository.
- **Private first:** issues go to a private repository. A maintainer decides what becomes a public issue. The V8.1 plan writes to public issues; starting private means spam or a missed private detail never becomes public by itself.
- **PortHub's part:** the queue and retries (`ReportQueue`), the sender (`Gateway`), and a page with its own consent and everything that is sent (`SendContent`).

### Why this host

| Option | Cost | Verdict |
|---|---|---|
| Cloudflare Worker + D1 | Free within the limits below; the paid plan starts at $5 a month | **Proposed.** No server to look after |
| Own server (ACRA's Acrarium, Sentry or our own) | Monthly rent, and updates and backups by us | More work and more private data than needed |
| GitHub only (filled-in issue, Discussions) | Free | What we have today. Players need an account, and "how it runs" stays uncollected |
| A GitHub key inside PortHub | Free | No. Anyone can take a key out of an APK |

### Free limits against what we'd use

Our own cap is 300 reports a day, far above what's expected.

| | Free per day | 300 reports |
|---|---|---|
| Requests | 100,000 | about 300, plus 144 timer runs |
| Database rows written | 100,000 | a few thousand |
| Storage | 5 GB in all | under 15 MB a day at the largest size, deleted after 30 days |

Over a free limit, Cloudflare's pages describe errors, not a bill. They don't say whether signing up needs a card. Each request and timer run gets 10 ms of processor time, so issue writing happens on the timer, a few at a time. In the trial, runs that signed in to GitHub used 18 and 25 ms; Cloudflare allows that now and then.
GitHub allows an app 5,000 requests an hour, and at most 80 new items a minute and 500 an hour.

## What is sent

Fields with a fixed meaning and, with a problem, the parts of the report the player left switched on. 48 KB at most:

| Kind | Contents | Ends up |
|---|---|---|
| How it runs | What `PlayReport` has now, and the note | `community.json`, without note or id |
| Problem | Port and version, PortHub's version, device model, chips, Android, driver, the step or error, the first lines of a crash, the player's words, and since form 2 the parts: how the game closed, its log, PortHub's log, settings and state, the device | An issue in the private repository, with the logs of the newest report that has them |

- **Logs go along since form 2** (PortHub 0.6.1). The first version left them out, and most of its reports couldn't be acted on: "no error given", without a device. They're switched on when the report opens, the player can switch each part off,
  and can read all of it before pressing Send. PortHub cleans them, cuts the middle out of long ones, and the service cleans them again. How a game runs still comes without logs, because those answers can be shown to everyone.
- **What isn't an error needs more than logs** (`Around.kt`): the buttons and axes Android gives a controller, the keyboard app, which touch layout is shown, the exact game files, heat and battery saver. A player who wrote nothing,
  about a problem PortHub knows no error for, is asked a question that fits it, and can still send the report as it is.
- **Not covered:** ports PortHub doesn't build can't say how they closed, and their logs are only found where PortHub may read. No screenshots are sent.
- **Older PortHub versions** told players that logs aren't sent. The service still takes their reports (form and consent 1), without parts.
- Consent is separate for the two kinds, never on beforehand, and asked for each report. The preview shows exactly what's sent.
- The service cleans the text again with the same rules and test examples as `ReportCleaner`.
- **Addresses:** to limit how much one sender posts, it keeps a scrambled form of the network address for a day. The scrambling key changes daily. Cloudflare itself sees the address, as any host does; the consent text says so.
- **Kept:** reports 30 days, then only counts. "Delete from the server" works in that time, with the report's random id. Deleting a report, or its 30 days ending, also takes its words out of the issue it became. GitHub keeps an issue's earlier versions; a maintainer can delete those in the issue's edit history.

## How it behaves

1. `POST /v1/reports` checks size, form, consent version and the form of every field; one it doesn't know is refused. Whether the port exists is checked when a report is accepted, so a new port doesn't need a new service. It answers accepted, already have it, or refused with a reason. PortHub says "sent" only after that answer.
2. **The same report twice** counts once: its id is unique in the database, written together with the count.
3. **The same problem from many players** becomes one issue: grouped by kind of error, the top lines of the crash, port, engine and CPU type. Versions are listed inside. The issue's counts are updated at most once a day, without comments.
4. **If GitHub doesn't answer** after making an issue: every issue carries a hidden mark of its group. Before trying again the service lists the app's own issues and looks for that mark. Only one timer run writes at a time.
5. **A closed issue** stays closed. If the problem comes back in a newer version, it gets a label for a maintainer to look at.
6. **Limits:** 10 reports an hour from one sender, 300 a day in all, 10 new issues a day; the rest waits. Cloudflare's own rate limiter only counts roughly and per location, so the counts are in the database.
7. **Text from players** is shown as plain text: no links, pictures, mentions or commands work in it.
8. **Off switch:** one setting stops everything. PortHub then keeps the report and offers Share and Save. Reporting never holds up setup or playing.

Anonymous reports can always be faked. "How it runs" therefore only counts after a maintainer accepted it, never overrides what PortHub tested, and always shows how many players said it.

## Accepting "how it runs"

`tools/community_reports.py` gets a command that fetches waiting reports with the maintainer's own Cloudflare sign-in, so the service needs no admin page. The maintainer accepts or refuses, and the tool writes `community.json`.
Later PortHub can fetch that file from this repository, so new answers don't wait for a release.

## Steps

| Step | Result | Needs from the user |
|---|---|---|
| 1. Service on this PC (done) | Worker, database and a pretend GitHub, with the tests below. Nothing online | - |
| 2. PortHub's side (done) | Sender, consent and Send button, switched off in normal builds | - |
| 3. Trial online (done on the Retroid) | A test copy with its own private repository. Reports sent from the Retroid and Thor | Cloudflare account, one private repository and one GitHub App (the real copy gets its own later); puts the keys in themself |
| 4. Turn on (done, 2026-12-25) | The real copy, a privacy text in the README and app, then a PortHub release | OK after seeing the trial's results |

Test and real copies have separate keys, databases and repositories. The keys never go into the repository, PortHub or a chat.

### Tests before turning it on

- The same id twice; many at once with the same problem; two different problems; a GitHub timeout after the issue was made; GitHub's rate limit; a withdrawn key; the service down.
- Too large, broken, unknown port, wrong consent version, a flood from one sender.
- Made-up tokens, emails, private paths, secret links, mentions and harmful text: none may show in the preview, the database, the service's log or an issue.
- Nothing is sent before consent, after cancelling, or after deleting a waiting report. No key in the APK.

### Looking after it

A daily look isn't needed: the timer opens one issue in the private repository when GitHub failed for an hour, or when it nears a limit or refuses unusually many reports. If GitHub stays out of reach, that issue only comes once it's back. Keys are replaced once a year, or at once if one leaks.

## To decide

1. **Private repository first**, as proposed, or public issues at once as in the V8.1 plan.
2. **Logs left out** of what's sent, as proposed, or a separate choice to include them. (Changed on 2026-12-31: they go along unless the player switches them off.)
3. **30 days** for keeping reports.

Step 1 was built with the proposals. Each can still change before the trial.

## Sources

- Cloudflare: [Workers limits](https://developers.cloudflare.com/workers/platform/limits/), [Workers prices](https://developers.cloudflare.com/workers/platform/pricing/), [D1 prices](https://developers.cloudflare.com/d1/platform/pricing/), [rate limiting](https://developers.cloudflare.com/workers/runtime-apis/bindings/rate-limit/)
- GitHub: [rate limits](https://docs.github.com/en/rest/using-the-rest-api/rate-limits-for-the-rest-api), [app sign-in](https://docs.github.com/en/apps/creating-github-apps/authenticating-with-a-github-app/authenticating-as-a-github-app-installation), [issues](https://docs.github.com/en/rest/issues/issues)
