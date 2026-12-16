# HANDOVER — Garmin Connect Personal API download

Work-continuation notes for "download FIT files via the Garmin Connect Personal
API" (GUI `garmin-disconnect` + TUI `garmin-shell`). Architecture summary is in
`CLAUDE.md` → *Garmin Connect Personal API download*; user docs in `README.md`.

## Status (2026-11-13)

**Phase 1 — API key setting: done.** `core::SettingsManager::{Set,Get}PersonalApiKey()`,
GUI *Settings → Garmin Connect* (5-line wrapped field), TUI *F9 → Settings →
Personal API Key* (`dialogs::InputBoxWrapped`). Settings file chmod 0600.

**Phase 2 — download: done.**
- `src/core/FitNaming.*` (shared naming; `garmin-rename-files` is a front-end now).
- `src/connect/` library (HTTP via libcurl, ZIP via libzip, planner, session).
- GUI: 🗘 button next to ◀ ▶, *File → Download from Garmin Connect…* (F6),
  options / conflicts / report dialogs (`src/gui/dialogs/GarminDownloadDialog.*`).
- TUI: F6 (also F-key bar + F9 menu), progress box with ESC cancel, per-conflict
  choice list, scrollable report; `--download <dir> <YYYY-MM> [--full]`.
- `build-deb.sh` depends on `libcurl4t64 | libcurl4, libzip5`.

**2026-12-02 — "Remember this folder" (GUI only).** Checkbox under the Folder
field of the options dialog (`GarminDownloadDialog`).
- Settings: `[Download] RememberFolder=0/1`, `Folder=<path>` via
  `SettingsManager::{Set,Get}Download{RememberFolder,Folder}()` (GUI adapter over
  the core generic `SetInt`/`SetString`).
- On open: remembered + saved folder exists → saved folder; otherwise the folder
  selected in the tree (`MainFrame::m_selectedFolder`, else the root dir).
- Unchecking immediately resets the input to the tree folder; checking keeps the
  current input.
- Persisted **immediately** when the checkbox is toggled (flag; plus the current
  folder when checked), when *Browse…* picks a folder while checked, and again on
  *Download* (catches a typed path). Closing/cancelling keeps what was persisted;
  only a hand-typed path without *Download* is lost. Unchecking leaves the old
  `Folder` value in the file.
- The TUI F6 flow is unchanged (still uses the current tree folder).
- Built; not clicked through yet.

**Verified**
- `test-connect` 194 checks, `test-core-settings`, `test-core-metadata`,
  `test-garmin-edit` — all pass.
- Live API, into a scratch dir: November 2026 (32 activities) downloaded in ~23 s;
  re-run *Only newer* → 2 "not newer"; *Full month* → 32 "already present", dir
  unchanged; tampered local file → 1 conflict, kept; October with newer local
  files → "nothing to download"; `--selftest` scan accepts all written `.meta`
  files without rewriting them; temp dir cleaned up.
- `garmin-rename-files` regression on a copy: renames + sidecar, skips when target exists.

**Not verified (needs a human)**
- GUI dialogs were built but not clicked through (no display automation here):
  button glyph 🗘 rendering with the system font, dialog layout/HiDPI, the
  wxProgressDialog cancel, the conflict dialog with many rows.
- TUI interactive flow (F6) was built but only the non-interactive mode was run.

## API facts (verified live 2026-11-13)

- Host `https://personal.connectapi.garmin.com` (China: `.garmin.cn`).
- Token: `POST /personalapitoken-service/personal-api/personal-api-key/token`,
  header `Authorization: ApiKey <key>` → **text/plain** RS256 JWT (~1.1 kB), 24 h.
  No refresh token. The client also accepts a JSON `{access_token}` form.
- List: `GET /activitylist-service/activities/search/activities?startDate&endDate&start&limit`
  (dates inclusive, LOCAL start date; `limit` default/max used 99; `excludeChildren`
  default true). Response: JSON array; used fields `activityId`, `activityName`
  (UTF-8, emoji), `startTimeLocal`/`startTimeGMT` (`YYYY-MM-DD HH:MM:SS`),
  `activityType.typeKey`, `manualActivity`. Also present: `beginTimestamp` (ms),
  `isParent`, `parent`.
- Download: `GET /download-service/files/activity/{id}` →
  `application/x-zip-compressed`, `Content-Disposition: attachment; filename="<id>.zip"`,
  one entry `<id>_ACTIVITY.fit`. Byte-identical to the watch's file.
- Rate limits: undocumented; no rate-limit headers seen. Client paces 300 ms
  between requests.
- The user's key is 133 characters (not 134).

## Decisions (from the user, 2026-11-13)

1. libcurl added as a dependency (CMake: `pkg_check_modules(LIBCURL/LIBZIP)` when
   GUI or shell is built).
2. Target = one level of the selected folder.
3. Only newer: request from the newest local file's date, drop ≤ its timestamp.
4. Conflict = exactly equal FIT `time_created` (no tolerance).
5. Identical = time_created + size + CRC (last 2 bytes).
6. Multisport: one FIT per parent activity (`excludeChildren=true`).
7. Non-FIT originals / manual activities: skipped, listed in the report.
8. TUI: F6 (was free) + F9 menu entry.
- Naming logic lives in core; `garmin-rename-files` stays as a front-end.
- All work happens in the OS temp dir; files are moved in at the very end.
- Errors (incl. rate limiting) are reported to the user.

## Possible follow-ups

- Network calls run on the UI thread (GUI progress dialog pumps events between
  requests; a single slow request blocks up to the curl timeout of 180 s). A worker
  thread would make cancel instant.
- Key expiry: Connect returns 401 → reported as "is the key valid and not expired?".
  Could show the expiry date if an endpoint for it exists.
- `.meta` name refresh: names come from Connect only at download time; later
  renames in Connect are not synced (scans never call the API). A "re-sync names"
  action could use the list endpoint (`activityName`) matched by FIT timestamp.
- A "Download" for a range of months could loop sessions (user asked for ≤ 1 month).
