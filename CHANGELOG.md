# Changelog

All notable changes to Garmin FIT Utilities will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [1.3.2-b] - 2026-12-13

### Added
- **Health Snapshot details** (sport 60): instead of sport fields, the details show Heart Rate (average,
  range), HRV (RMSSD, SDRR), Pulse Ox (average, range), Stress (average with Garmin's level, range) and
  Respiration (average, range). `garmin-shell` (F3) draws a colored sparkline per measure; the GUI shows the
  values in its first box and adds Pulse Ox, Stress and Respiration graphs; Export to GPX is hidden.
  Undocumented fields named: session `+max_stress` (201), `+min_spo2` (227), `+max_spo2` (228), record
  `+spo2` (133).
- `garmin-edit show activities -d, --details <directory|file>`: prints the details view of each activity,
  the same as `garmin-shell` shows with F3.
- `garmin-shell --version`.
- `mockups/`: the design of the coming Qt6 GUI (interactive HTML, screenshots, TUI layout).

### Changed
- **One version for all programs**, set in the top-level `CMakeLists.txt` (`garmin-edit` was 1.3.1, the GUI
  1.0.2, `garmin-rename-files` 1.0.0, `garmin-points-visited` 1.1.0). Until the Qt6 GUI is complete, each
  feature raises the patch number with a `-b` (beta) suffix.

### Fixed
- **Avg Respiration** in the details views (GUI, `garmin-shell`) was wrong for files with
  `enhanced_avg_respiration_rate` (session field 169, uint16 with scale 100): only its low byte was read,
  e.g. 16.75 brpm showed as 139 brpm.


### Changed (breaking)
- **`garmin-edit` uses `--switches`** for all optional and mode-selecting arguments; only files stay
  positional. The old positional forms are no longer accepted:
  - `show message [--offset] [--raw] [--degrees] [--messages LIST] [--fields LIST] <file>`
  - `show gpx --distance <gpx>`; `replace gpx [--session | --advanced] <fit> <gpx> <new fit>`
  - `replace product --from <id> --to <id> <file> <new file>`
  - `replace sport --sport S [--sub-sport SS] <in> <out>`
  - `set raw --type u8|u16|u32|s --offset N --value V <file> <new file>`
  - `set timestamp --time YYYY-MM-DD-HH:mm:ss <file> <new file>`
  - `convert course [--lap M] [--speed KMH] [--gpx-timestamp] <gpx> <fit>` (replaces `"lap=..|speed=.."`)
  - `convert tcx [--sport S [--sub-sport SS]] <tcx> <fit>`
  - Every command accepts `help`, `--help` or `-h`; unknown messages/fields/switches are reported as errors.

### Added
- **Compressed activity files (`.fit.7z`)**: a 7-Zip archive holding `x.fit`, compressed with the highest
  setting (15-40 % of the original size). All tools read `x.fit.7z` like `x.fit`, and an output name
  ending with `.fit.7z` is written compressed. `garmin-edit replace compress <fit>...` compresses in place
  (verified before `x.fit` is removed, never overwrites). The GUI and `garmin-shell` mark compressed
  activities with 📚︎ before the date and have *Compress* in the activity context menu (new in
  `garmin-shell`: right click or Shift-F10) and *Tools > Compress...* for the selected folder and its
  subfolders. The `.meta` sidecar stays `x.meta`, so names and flags are kept. **libarchive is a new
  mandatory build dependency** (`libarchive-dev`).
- **Replace Track / Move Track**: `garmin-edit replace gpx --move LAT LON` moves the track so that it starts
  at the given point. The track is rotated over the globe (not shifted by the lat/lon difference), so its
  shape, size and orientation to the north are kept anywhere. Without a GPX file
  (`replace gpx --move LAT LON <fit> <new fit>`) the activity's own track is moved. A new section in the
  GUI's Editor tab (current and new track side by side, *Advanced* on by default, *Session only*, *Move
  the start to*) and F4 > Replace Track in `garmin-shell` (tracks drawn with Braille characters). The
  logic is the wx-free `TrackReplacer` in `src/core`; `test-core-track` checks it with the Garmin SDK
  decoder.
- `garmin-shell`: an open-file dialog (used for choosing the GPX file); Ctrl-U clears an input box.
- **Shorten Activity**: cut the beginning and/or the end of an activity (e.g. a forgotten timer).
  `garmin-edit replace shorter [--start T] [--end T] <fit> <new fit>` (at least one of the switches is
  required), a section in the GUI's Editor tab (speed graph with draggable markers, GPS track preview,
  before/after summary) and F4 > Shorten Activity in `garmin-shell` (block-character speed graph).
  The logic is the wx-free `ActivityShortener` in `src/core`; `test-core-shortener` checks the results
  with the Garmin SDK decoder.
- `garmin-edit show activities --meta`: the Garmin Disconnect / Garmin Shell list (Date, Name, Sport,
  Duration, Work, Result, Avg HR, Device) from `.meta` sidecars, computed from the FIT file when a
  `.meta` is missing or stale. Never writes `.meta` files.
- `garmin-edit show activities --fields "a|b|c"`: choose `session` fields as columns; with `--meta`,
  matching fields come from the `.meta` file. `--list-fields` lists the names.
- `test-garmin-edit`: tests for argument parsing, message/field filters and activity tables (checked
  against `.meta` files and the Garmin SDK decoder).
- Bash completion for the new switches.

### Changed
- `replace gpx` now also recalculates the start/end positions and the bounding boxes (`nec`/`swc`) of the
  laps and the session from the new record positions (only the session start/end were set before).
- `replace gpx --advanced` interpolates every record at exactly its distance along the GPX track. Before,
  the position within a GPX segment was measured from the first record in that segment instead of the
  GPX point, so the records lagged behind by up to one record spacing.

### Fixed
- **Slow start with many `.fit.7z` files** (1.0.2): checking a compressed file's `.meta` decompressed the whole
  archive on every start. The `.meta` now also keeps the archive's `compressed_size` and `compressed_mtime`;
  when they match, nothing is decompressed. Archives compressed before this are decompressed once more and
  then get the two keys.
- **No window during a slow start** (1.0.2): the GUI scanned the last directory before showing its window. The
  window now appears first, and loading a directory (start, Refresh, Open Directory, Time tree) shows a
  progress dialog when it takes longer than half a second; `garmin-shell` shows a progress box the same way.
- **Calendar drawn over other controls** (1.0.2): after a flagged (striped) activity was drawn, the clip
  of the calendar window was reset, so a scrolled calendar painted over the month selector, the tabs and the
  status bar.
- `replace gpx`: a record without a `distance` field read a random offset; the session offsets were
  uninitialized when the file had no session.
- `CommandArgsParser`: a bool argument set to `false`/`off`/`0` was stored as `true`.
- `set timestamp help` compared C strings by pointer and never showed the help.
- `BinaryMapper`: `readU32` and `readU64` advanced the offset by 2 bytes instead of 4 and 8, and
  `readU64` sign-extended bytes; developer field offsets were wrong; `devFieldCount`, `headerParsed` and
  `dataParsed` were uninitialized; the definition lookup used an unsigned loop counter that could not end.
  Definition and data records now know their size in the file, and a mapper can be built from memory.

## [1.0.0] - 2025-09-26

### Added
- **Command-line utilities suite**:
  - `garmin-edit`: File analysis and editing utility with hierarchical commands
  - `garmin-rename-files`: Batch rename FIT files using File ID timestamps
  - `garmin-points-visited`: Check if activity tracks visited specific coordinates
  
- **GUI Application (`garmin-disconnect`)**:
  - Comprehensive sports activity manager with tabbed interface
  - Activities table with real-time FIT file parsing and sorting
  - Activity details panel with comprehensive file information display
  - File tree panel with dual view modes (Folder/Time hierarchy)
  - Product Editor tab for changing device product IDs
  - Cross-platform file manager integration
  - Context menus for "Open Folder" and "Open Containing Folder"
  - Drag & drop functionality (COPY by default, MOVE with SHIFT key)
  - Settings persistence with cross-platform config storage
  - Window size/position memory and directory restoration
  
- **Technical Features**:
  - Custom binary FIT parser (10x+ faster than Garmin SDK)
  - Cross-platform compatibility (Windows, Linux, macOS)
  - wxWidgets GUI framework for native look and feel
  - Interface-based architecture with `IFileOperations` for code reuse
  - Comprehensive error handling and user feedback
  - Automatic file manager detection (Nautilus, Dolphin, Nemo, Explorer, Finder)
  
- **Build & Packaging**:
  - CMake build system with configurable components
  - Debian package creation scripts (full and quick versions)
  - Desktop integration with .desktop file and application icon
  - Man pages and comprehensive documentation
  - Dependency management and verification

### Technical Details
- **Languages**: C++20 with modern standard library usage
- **Dependencies**: pugixml, wxWidgets, Garmin FIT SDK
- **Architecture**: Modular design with binary-mapper/scanner framework
- **Performance**: Direct byte manipulation for fast file processing
- **UI Framework**: wxWidgets for cross-platform native GUI

### Known Limitations
- Requires Garmin FIT SDK to be placed at `../FitSDKRelease_21.171.00/`
- Some advanced FIT file features may not be fully supported
- Testing primarily done on Linux systems

---

## Version Format
- **MAJOR.MINOR.PATCH** following Semantic Versioning
- **MAJOR**: Incompatible API changes or major feature overhauls
- **MINOR**: New functionality in a backwards compatible manner  
- **PATCH**: Backwards compatible bug fixes and minor improvements