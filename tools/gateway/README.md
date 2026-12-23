# Report gateway

The service behind "send" for reports: [docs/report-gateway.md](../../docs/report-gateway.md) says what it does and why. **It isn't online anywhere**, and PortHub has no code that sends to it yet.

| File | What it does |
|---|---|
| `src/index.js` | Takes and deletes reports; every ten minutes deletes old ones and writes issues |
| `src/report.js` | What a report may contain, which ones are the same problem, how an issue looks |
| `src/clean.js` | Takes private details out again, with `ReportCleaner.kt`'s rules. Both are tested with `cleaner-cases.json` in the app's tests: change them together |
| `src/github.js` | Signs in as the GitHub App and writes issues |
| `migrations/` | The database |

## On this computer

```
npm install
npm test
```

The tests run the real service with a local database and a pretend GitHub (`test/helpers.js`). They reach nothing online.

## What it needs online (later)

- A Cloudflare account, and a GitHub App with only **Issues: read and write**, installed on one repository. The trial and the real copy each get their own environment in `wrangler.jsonc`, database, app and repository.
- Two secrets, set by the owner with `npx wrangler secret put <name> --env <environment>`: `GITHUB_KEY` (the app's private key file as GitHub gives it) and `SENDER_KEY` (any long random text). They never go into this repository.
- The variables `GITHUB_REPO` (`owner/name`), `GITHUB_APP` (the app's id) and `GITHUB_INSTALLATION`.

A new database starts **switched off**. The switch is one row, and works at once:

```
npx wrangler d1 execute DB --remote --env <environment> --command "UPDATE settings SET value = 'yes' WHERE name = 'open'"
```

## What PortHub sends

`POST /v1/reports` with JSON, 16 KB at most. Fields it doesn't know are refused, so nothing extra can slip in.

- Always: `v` (1), `consent` (1), `id` (random UUID), `kind`, `port`, `release`, `app`, `model`, `android`. Optional: `chip`, `gpu`, `driver`, `engine`, `words`.
- `kind: "play"`: `result`, optional `smooth` and `problems`, with `PlayReport`'s names.
- `kind: "problem"`: `type`, `abi`, optional `step`, `error`, `stack`.

| Answer | Meaning |
|---|---|
| 200 `accepted`, `duplicate` | It has the report |
| 400, 413 `refused` | It never will; `reason` says which field |
| 429, 503 `later`, `off` | Try again after `Retry-After` seconds |

`DELETE /v1/reports/<id>` deletes a report. `GET /v1/status` says whether it's open.
