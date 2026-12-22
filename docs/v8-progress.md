# V8.1: PortHub and Forge

The specification is the "PortHub + Forge SDK Consolidated engineering handoff" of 22 December 2026 (V8.1, sections 00 to 30). It
replaces the V8 infrastructure plan of 17 December. That plan's detail on stages, tasks, readiness, storage and library data still helps
where V8.1 is shorter; where they differ, V8.1 counts.

## Order (set 2026-12-22)

| Step | What | Comes from |
|---|---|---|
| 1. Gate 0, baseline | Finish the import audit (LF0) as part of a wider one: what exists, what's partial, what's missing. The blank GOG sign-in and the Android 10 crash (issue 5) were fixed in V7 Phase 1 (42533c5), so they aren't investigated again. | V8.1 sections 22 and 24, addendum LF0 |
| 2. Gate 1, foundations | Guest mode and a setup guide that can be skipped. Game identity and its migration. Provider contracts, device capabilities, runtime choice. Forge Vault. Lasting jobs. ARM32 regression tests. Local logs and crash recovery (FGE-025, 026). Release signing key and update safety. | Sections 03 to 08, 10, 11, 26; addendum LF1 to LF3; signing and channels from V7 Phase 9 |
| 3. Gate 2, first adapters | Wrap the existing runners. Bomb Rush Cyberfunk as a small pilot. Runner bridge and manual cloud saves. Storage list and rollback. Report screen, native crash details and queue (FGE-027, 030, 032, 033). | Sections 12 to 14, 20, 27; addendum LF4 and LF5 |
| 4. Gate 3, expansion | GameMaker, FNA, Linux ARM and native templates. Touch and mods as shared services. Community reports and Discover. The report gateway (FGE-028, 029, 031, then 034). Supporter Preview. | Sections 15 to 17, 28, 29; rest of V7 Phase 9 |
| 5. Port checks | The rest of V7 Phase 8: Set up and play tests per recipe, and moving Semi-auto and Manual games up. Also addendum LF6. | V7 appendices B and C, `recipe-migration.md` |
| 6. Legal review | Last, but licences are still checked before anything new ships. | Its own plan |

### What's put off, and what isn't
- **Put off:** going through the recipes one by one, new device Set ups of owned games, and raising setup levels.
- **Not put off:** fixing crashes people report, and the regression tests each gate needs on a few games that already work. Without
  those, a change to the shared code could break them unseen.

## How the import addendum fits
The addendum's work becomes Forge Vault (section 05); there is one import path, not two. V8.1 decides where the two differ:

| Subject | Addendum | V8.1, which counts |
|---|---|---|
| Unknown or changed files | Blocked unless a recipe allows them | Allowed when they're compatible, and shown as unknown |
| Exact hashes | On critical files of every trusted build | Only for patches that need an exact layout, and for downloaded files |
| Check levels | Verified, limited, incomplete, unsupported, unknown, unsafe | Quick, Recommended, Full integrity, Manual; the addendum's words describe the result |
| Signed list of trusted builds | First milestone | Only once a patch or full check needs it |

Unchanged from the addendum: originals are only read, imported programs are never run to inspect them, unsafe archives are refused, nothing
is uploaded, and a match says nothing about ownership.

## Needs a decision before it starts
- **Windows translation (FEX, Wine, DXVK):** V8.1 lists it as research. The standing rule is native ports first, with this shelved.
- **Report gateway:** hosting, a GitHub App and a retention policy.
- **Hades I performance and mods:** on hold until asked for.
- **Supporter features and noncommercial licences:** some upstream projects don't allow them.
- **Weekly search for new ports:** no scheduled jobs until their cost is known.

## Status
| Part | State on 2026-12-22 |
|---|---|
| Gate 0 | Done 2026-12-22: the report is `v8-baseline.md`, with the faults found, status by section, migration map and backlog |
| Gate 1 | Started 2026-12-22: steps 1 and 2 of the backlog done, see below |
| Android 10 crash (issue 5) | Fixed in 42533c5, released; the issue is still open until someone confirms it |
| Blank GOG sign-in | Done in 42533c5: failures are explained, with Try again, Start fresh and browser steps |
| Skippable setup guide | Done: every page can be skipped and leads to Home, with or without an account |
| Crash capture | PortHub's own crashes and exit reasons are kept and shown; the Hades log is in its report. No shared log yet |
| Everything else | See `v8-baseline.md` |

## Next
Gate 1, step 3 of the backlog in `v8-baseline.md`: a shared log and one cleaner for all reports.

## Gate 1, steps 1 and 2 (2026-12-22)

**Changed**
- No screen needs an account any more (`StartScreen.kt`). Skip and "Not now" lead to Home, and the accounts screen always has Back and Done.
- An empty library says how to add games. Discover shows PortHub's own ports when it has never been online.
- PortHub asks for notifications when the first setup or download starts, not when it first opens.
- Picked files that need a copy get a safe name, and a second file of the same name is kept (`ImportedFiles.kt`). Removing a folder no
  longer keeps games of another folder whose name starts the same.
- Android 8: checking who signed an installed app no longer uses Android 9's fields.
- `acb-android` is marked unavailable, because its page is gone from GitHub.

**Verified**
- 280 unit tests. Lint has 9 errors left, none of them real Android 8 problems.
- Emulator, Android 16, clean install, no network: skip to Home, Library, Discover, accounts and back, and a restart.
- Emulator, no account: open and leave Steam's sign-in, add a console file through Android's picker, restart, remove it, install over
  the app, open the guide again.

**Not verified**
- Signing out of the last account, a sign-in that fails, and a setup from start to finish without an account.
- The new moment for the notification question.
- Android 8: there is no such device or emulator here.

**Known:** a file added while a scan is running isn't looked at until the next scan, because `Backups.rescan` returns at once then.
