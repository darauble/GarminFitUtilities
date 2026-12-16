# FIT File Writer Implementation Notes

## Overview

This document contains notes about the FIT file writer implementation in `GarminFitUtilities/src/writers/`.

## Architecture

The writer system mirrors the existing reader architecture:

**Reading Side:**
- `BinaryMapper` - low-level binary file parsing
- `BinaryScanner` - abstract base class for iterating through messages
- Concrete scanners (PrintScanner, CoordinateReplacementScanner, etc.)

**Writing Side:**
- `BinaryWriter` - low-level binary file creation
- `BinaryBuilder` - abstract base class for building messages
- Concrete builders (user-defined)

## Key Design Decisions

1. **Dynamic Message Construction**: Messages are built dynamically using field names, with the Garmin SDK metadata automatically resolving field numbers and types.

2. **std::variant for Type Safety**: Field values use `std::variant` instead of C unions, providing type safety and support for `std::string`.

3. **Auto-Detected Endianness**: System architecture is auto-detected at runtime; no manual configuration needed.

4. **Auto-Initialization**: All field values are automatically initialized to FIT INVALID constants when a data message is created.

5. **SDK Field Ordering**: Fields are automatically sorted by SDK field number, not insertion order.

6. **Timestamp Conversion**: Unix timestamps are automatically converted to Garmin timestamps (field 253 or DateTime type).

7. **FIT Profile Extension**: always use `fit_profile_ext.hpp` header and its functionality (extending "unknown" messages and fields).

8. **GUI Resolution**: always use `FromDIP()` when size is required to be set in pixels.

## Components

### field-utils.hpp
Utility functions for:
- Getting size from base type
- Detecting "Z" variants (zero-invalid types)
- Getting INVALID values for each type
- System endianness detection
- Timestamp conversion

### message-definition.hpp/cpp
- Defines message structure and fields
- Looks up message/field numbers from SDK
- Calculates field offsets
- Validates field existence
- Supports arrays and strings

### data-message.hpp/cpp
- Holds field values using `std::variant`
- Auto-initializes fields to INVALID values
- Provides fluent setter interface
- Auto-downcasts from uint64_t/int64_t
- Validates array sizes
- Validates timestamp fields are set

### binary-writer.hpp/cpp
- Low-level byte writing with endianness support
- Writes definition and data messages
- Manages dynamic buffer growth
- Calculates and writes CRC
- Auto-detects system architecture

### binary-builder.hpp/cpp
- Abstract base class for creating FIT files
- Template method pattern (begin � createMessages � end)
- Fluent API for definitions and data
- Writes messages in creation order
- Only writes definitions when first data message needs them

## Usage Example

```cpp
class MyActivityBuilder : public BinaryBuilder {
public:
    MyActivityBuilder(BinaryWriter& writer) : BinaryBuilder(writer) {}

    void createMessages() override {
        // Define file_id
        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);

        // Define record
        definitionMessage("record", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("heart_rate", FIT_BASE_TYPE_UINT8);

        // Create messages
        newDataMessage("file_id")
            .setField("type", 4ULL)  // FIT_FILE_ACTIVITY
            .setField("manufacturer", 255ULL)
            .setField("time_created", 1704067200ULL);  // Unix timestamp

        newDataMessage("record")
            .setField("timestamp", 1704067200ULL)
            .setField("position_lat", -123456789LL)
            .setField("position_long", 987654321LL)
            .setField("heart_rate", 150ULL);
    }
};

int main() {
    BinaryWriter writer;
    MyActivityBuilder builder(writer);
    builder.build();
    writer.save("activity.fit");
}
```

## Future Enhancements

### Developer Fields Support
- Add `addDeveloperFieldDefinition()` to `MessageDefinition`
- Support `field_description` and `developer_data_id` messages
- Store developer field metadata in builder
- Write DEV_DATA_MASK (0x20) in definition headers when developer fields present
- Initialize developer fields with appropriate INVALID values

**Implementation Notes:**
- Developer fields have numbers 0-255 and are stored separately from standard fields
- Require field_description message to define metadata (name, units, type)
- Require developer_data_id message to identify developer/app
- Written after standard fields in definition message

### Subfield Support
- Dynamic field substitution based on reference field values
- Example: `product` field changes interpretation based on `manufacturer` value
- Would require runtime subfield resolution during message creation
- SDK provides subfield maps via `Profile::GetSubField()`

**Implementation Notes:**
- Subfields share the same field number but different interpretation
- Require checking reference field value to select correct subfield
- Could add `setSubField()` method that accepts reference field context

### Compressed Timestamps
- Add `setCompressedTimestamp()` method to DataMessage
- Calculate 5-bit offset from last full timestamp
- Use compressed headers: `0x80 | (local_num << 5) | offset`
- More efficient for high-frequency data (sensor data at 1Hz+)

**Implementation Notes:**
- Compressed timestamp only stores 5-bit offset (0-31 seconds)
- Requires tracking last full timestamp per message type
- Header format: bit 7=1 (compressed), bits 6-5=local message number, bits 4-0=time offset
- Falls back to full timestamp when offset exceeds 31 seconds

### Additional Validation
- Cross-message validation (e.g., session times match record time range)
- Value range checking against FIT profile constraints
- Required field dependencies (e.g., if speed is set, distance should be set)
- Warn on invalid field combinations

**Implementation Notes:**
- Could add validation rules to MessageDefinition
- SDK Profile::FIELD structure contains some constraints
- May require custom validation callbacks

### Performance Optimizations
- Batch field writes for better cache locality
- Pre-calculate message sizes to reduce buffer reallocations
- Use memory pools for message objects
- Consider SIMD for CRC calculation

### Additional Builder Types
- **CourseBuilder**: Create course files with turn-by-turn navigation
- **WorkoutBuilder**: Create structured workout definitions
- **SettingsBuilder**: Create device settings files
- **DeviceInfoBuilder**: Helper for device_info messages

## Implementation Status

**Completed:**
-  field-utils.hpp - Type utilities and helpers
-  message-definition.hpp/cpp - Message structure and field definitions
-  data-message.hpp/cpp - Field value storage and setters
-  binary-writer.hpp/cpp - Low-level binary writing
-  binary-builder.hpp/cpp - Abstract builder base class
-  Test program demonstrating activity file creation

**Not Implemented:**
- L Developer fields
- L Subfields
- L Compressed timestamps
- L Advanced validation
- L Specialized builder classes (Course, Workout, etc.)

## Known Limitations

1. **No compressed timestamps**: All timestamps are full 32-bit values
2. **No developer fields**: Only standard FIT fields supported
3. **No subfields**: Cannot dynamically resolve subfield values
4. **Basic validation**: Only timestamp field validation implemented
5. **Single local message type**: Each message type gets one local number (max 16 types)
6. **Vector capacity limits**: Current implementation reserves space for 10 message definitions and 100 data messages. If exceeded, vector reallocation could invalidate stored pointers (see Critical Bugs Fixed section)

## Critical Bugs Fixed

### Bug 1: Vector Reallocation Causing Pointer Invalidation
**Date Fixed**: 2025-10-15

**Problem**:
- `BinaryBuilder` stores `MessageDefinition` objects in a `std::vector<MessageDefinition>`
- `DataMessage` objects store raw pointers to these `MessageDefinition` objects
- When the vector grows beyond capacity, it reallocates, invalidating all stored pointers
- This caused field definitions to appear empty (field count = 0) during writing
- Resulted in corrupted FIT files and segmentation faults

**Solution**:
- Added `definitions.reserve(10)` and `dataMessages.reserve(100)` in `BinaryBuilder` constructor
- Pre-allocates sufficient capacity to prevent reallocation during typical usage
- **IMPORTANT**: This is a **temporary workaround**, not a complete fix
  - Works fine for files with ≤10 message types and any number of data messages
  - Most activity files use 5-10 message types (file_id, record, lap, session, event, activity, etc.)
  - If you need >10 message types, increase the reserve value or implement the proper fix below

**Proper Fix (Future Enhancement)**:
Remove the raw pointer storage and always use the index. Two options:

**Option 1: Pass definitions vector to DataMessage methods**
```cpp
// In DataMessage, remove: const MessageDefinition* definition;
// Add parameter to methods that need it:
void DataMessage::validate(const std::vector<MessageDefinition>& definitions) const {
    const MessageDefinition& def = definitions[definitionIndex];
    // ... use def instead of definition
}
```

**Option 2: Use std::vector<std::unique_ptr<MessageDefinition>>**
```cpp
// In BinaryBuilder:
std::vector<std::unique_ptr<MessageDefinition>> definitions;
// Pointers remain valid even when vector grows
```

**Impact**: Critical - Without reserve() or proper fix, FIT files are completely corrupted when exceeding capacity

### Bug 2: Endian Bit Handling in Base Types
**Date Fixed**: 2025-10-15

**Problem**:
- FIT base type constants from SDK include an endian flag bit (bit 7 = 0x80)
- Examples: `FIT_BASE_TYPE_UINT16 = 0x84`, `FIT_BASE_TYPE_UINT32 = 0x86`
- Initial implementation incorrectly stripped this bit before writing to file
- This caused decoders to misinterpret byte order, reading multi-byte values backwards
- Example: manufacturer value 255 (0x00FF) was decoded as 65280 (0xFF00)

**Solution**:
- On **little-endian systems** (defaultArchitecture=0): Write base types WITH endian bit set (0x84, 0x86, etc.)
  - Bit 7 = 1 indicates little-endian data to the decoder
- On **big-endian systems** (defaultArchitecture=1): Clear the endian bit (0x04, 0x06, etc.)
  - Bit 7 = 0 indicates big-endian data to the decoder
- The endian bit in each field's base type tells the decoder which byte order was used for that specific field

**Code Location**: `binary-writer.cpp::writeDefinitionMessage()`

```cpp
uint8_t baseTypeToWrite = field.baseType;
if (defaultArchitecture == 1) {
    // On big-endian systems, clear the endian flag
    baseTypeToWrite &= ~0x80;
}
// On little-endian systems, keep the flag set
```

**Impact**: Critical - Without this fix, all multi-byte values are decoded incorrectly

### Validation Tools Used
- `garmin-edit show message <file>` - Dynamic FIT file analyzer, not tied to specific SDK version
  - Best validation tool as it reads everything dynamically, including undocumented fields
  - Crashed with `map::at` error before endian bit fix
- `java -jar FitCSVTool.jar <file>` - Official Garmin SDK decoder
  - Would decode but show incorrect values before endian bit fix
- Real Garmin device FIT files used as reference for hex dump comparison

## Testing

Test files can be validated using:
- Garmin FIT SDK tools (`FitCSVTool.jar`)
- Online validators
- Import into Garmin Connect
- Third-party FIT libraries

Example validation:
```bash
java -jar FitCSVTool.jar -b test_output.fit
```

## GUI Implementation - Sport Icon Rendering

**Date Implemented**: 2025-10-31

### Overview
Implemented sport icon rendering throughout the GUI using the Garmin `connect-icons.ttf` font. Sport icons display correctly in dropdowns, static text, and list controls with proper font handling.

### Components

#### 1. Product Editor Panel - Sport/Subsport Dropdowns
**Files**: `src/gui/panels/ProductEditorPanel.hpp`, `src/gui/panels/ProductEditorPanel.cpp`

- **SportComboBox**: Custom `wxOwnerDrawnComboBox` class with mixed-font rendering
  - Overrides `OnDrawItem()` to render icon character with icon font, text with system font
  - Handles both dropdown state (wxODCB_PAINTING_CONTROL) and expanded state (wxODCB_PAINTING_SELECTED)
  - Explicitly sets text color to black to prevent white-text-on-white-background bug

- **SportStaticText**: Custom `wxWindow` class for "Current Sport" display
  - Implements `OnPaint()` to render icon + text with different fonts
  - Extracts first character as icon, renders rest as text

- **Features**:
  - "Show Sport Codes" checkbox to conditionally display sport/subsport numeric IDs
  - Generic subsport (ID 0) displays parent sport name instead of "Generic"
  - Friendly names from `Sports::sportMetadata` instead of uppercase BiMap keys
  - Sport/subsport relationship filtering (subsport dropdown shows only allowed subsports)

#### 2. Activities Panel - Icon Column
**Files**: `src/gui/panels/ActivitiesPanel.hpp`, `src/gui/panels/ActivitiesPanel.cpp`

- **DragDropListCtrl**: Extended with custom paint handler
  - `OnPaint()` with `CallAfter()` approach to paint over default GTK rendering
  - Uses `wxClientDC` to draw icons after native list control rendering completes
  - Only processes visible items for performance
  - Icon font loaded at 11pt (default list size)

- **Known Limitation**: Brief flicker during scrolling where default font appears before icon font paints over it. This is a limitation of wxListCtrl on GTK - proper fix would require wxDataViewListCtrl with custom renderers or virtual list with full owner-draw support.

#### 3. Activity Details Panel - Sport Header
**Files**: `src/gui/panels/ActivityDetailsPanel.hpp`, `src/gui/panels/ActivityDetailsPanel.cpp`

- **SportHeaderText**: Custom `wxWindow` class for mixed-font rendering
  - Implements `DoGetBestSize()` to calculate proper control size based on text + icon
  - `OnPaint()` renders icon with icon font (16pt, +5 from default), text with normal font
  - `InvalidateBestSize()` called when label changes to recalculate size
  - Uses `wxEXPAND` flag in sizer to fill available horizontal space

### Data Flow

1. **Metadata Loading**:
   - `Sports::sportMetadata` (defined in `src/metadata/sports.cpp`) contains friendly names and icon Unicode characters
   - Example: `{ FIT_SPORT_RUNNING, { "Running", u8"\uE901" } }`

2. **Session Scanning**:
   - `SessionScanner` (src/parsers/session-scanner.hpp) extracts sport icons via `getSportIcon()` and `getPrimarySportIcon()`
   - Handles Generic subsport by returning parent sport icon/name
   - Returns friendly names from metadata instead of BiMap uppercase keys

3. **Cache Compatibility**:
   - `MetadataCache` (src/gui/utils/MetadataCache.cpp) loads/saves `sportIcon` field
   - Old cache files without icon data gracefully degrade (empty icon string)

### Font Loading

Icon font loaded using `wxFont::AddPrivateFont()`:
```cpp
wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
    if (wxFont::AddPrivateFont(fontPath)) {
        wxFont iconFont = wxFont(wxFontInfo(SIZE).FaceName("connect-icons"));
        // SIZE: 11pt (list), 16pt (details header), varies by control
    }
}
```

### Custom Rendering Pattern

All custom controls follow this pattern:
1. Extract icon character (first character before space or entire string if single char)
2. Measure icon extent with icon font, text extent with normal font
3. Draw icon at position X, offset text by icon width + spacing
4. For sizing: implement `DoGetBestSize()` to sum icon + text widths

**Clipping in paint handlers (GTK3)**: never call `wxGraphicsContext::ResetClip()` (nor rely on
`DestroyClippingRegion()`) on a context made from a `wxPaintDC`. It becomes `cairo_reset_clip()`, which also
drops GTK's clip to the window, so later drawing lands over other controls (the scrolled calendar painted
over the tabs). Wrap a temporary clip in `gc->PushState()` / `gc->PopState()`, or `wxDCClipper` for a DC.

### Display Locations

- ✅ Product Editor: Sport/Subsport dropdowns with icons
- ✅ Product Editor: "Current Sport" display with icon
- ✅ Activities Panel: Icon column (column 0, 40px wide, centered)
- ✅ Activity Details Panel: Sport header with large icon (16pt font)

### Configuration

**Icon font sizes**:
- Activities list: 11pt (default, matches list text)
- Product Editor dropdowns: 11pt (default)
- Product Editor "Current Sport": 11pt (default)
- Details panel header: 16pt (+5 from default)

To adjust sizes, modify `wxFontInfo(SIZE)` in respective constructors.

## Shared Core Library (wx-free) and the `garmin-shell` TUI

**Date Implemented**: 2026-09-25

### Motivation

The `.meta` sidecar cache, the settings store, the data-directory resolver, and the
FIT→display bridge were originally written against wxWidgets (`wxString`, `wxConfig`,
`wxFileName`, `wxStandardPaths`). To add a terminal (ncurses) front-end without
dragging wxWidgets — and transitively Mapnik/OSMScout/Cairo — into a TUI binary,
this shared infrastructure was extracted into a wx-free `src/core/` library built on
the C++ standard library only. Both the GUI (`garmin-disconnect`) and the TUI
(`garmin-shell`) link `core`, so there is a single implementation of the settings
file and the `.meta` format, guaranteeing they stay interoperable.

### `src/core/` components (STL only, no wx, no FIT SDK except the bridge)

- **`IniFile.hpp/.cpp`** — Minimal INI reader/writer compatible with the on-disk
  format wxFileConfig produces for the `garmin-disconnect` application
  (`~/.garmin-disconnect` on Linux). Root-level keys appear before any `[Section]`;
  nested groups use `[Group/Subgroup]`; entries are `key=value`. wxConfig path
  syntax (`/last_directory/gpx_export`) maps to section `last_directory`, key
  `gpx_export`. **Preserves unknown keys/sections and their order on a round-trip**
  so the GUI's `FavoriteProducts`, `map_osm_file`, HR zones, etc. survive a TUI
  write and vice-versa.

- **`SettingsManager.hpp/.cpp`** — Singleton over `IniFile`. Write-through (each
  setter loads, mutates, saves), mirroring `wxConfig::Flush()`. Same keys as the
  GUI. `SetFilePathForTesting()` is a test seam.

- **`MetadataCache.hpp/.cpp`** — `.meta` sidecar reader/writer, **byte-for-byte
  compatible** with the previous wx implementation: two header comment lines + a
  blank line, fixed key order (`checksum, flags, name, sport_name, sport,
  sub_sport, timestamp, date, duration, distance, speed_pace, heart_rate, laps,
  impact_load, ascent, descent, met, product_id, product_name`), extra keys
  appended, UTF-8, Unix line endings. Cache validity is decided by comparing the
  FIT file checksum (last 2 bytes, little-endian) against the cached `checksum`.
  `SaveToCache(..., preserveName=true)` preserves the user-edited `name` and
  `flags` while refreshing all other fields.

- **`FavoriteProducts.hpp/.cpp`** — named product IDs (`FavoriteProducts/Count`,
  `FavoriteProducts/ProductN/{ID,Name}`), the same layout the GUI Product Editor
  writes. `Save()` rewrites the list and `DeleteGroup`s stale `ProductN` sections
  when it shrinks; `GetProductDisplayString()` uses `FindName()`.

- **`ActivityDisplayData.hpp`** — STL (`std::string`) version of the display model.

- **`ActivityDisplayBuilder.hpp/.cpp`** — `PopulateFromScan()` (the FIT
  `ActivityData` → display-data bridge, the STL counterpart of the GUI's
  `ActivitiesPanel::PopulateDisplayDataFromScan`) and `GetProductDisplayString()`
  (favorites lookup from settings). This is the only core file that includes the
  FIT SDK/parsers.

- **`DataDirectoryResolver.hpp/.cpp`** — `std::filesystem`-based resolver mirroring
  the GUI priority order (user-configured `data_directory` → system locations →
  executable-relative → CWD), using `osmconf.ini` as the data-dir marker.

### GUI refactor (adapters)

`src/gui/utils/{SettingsManager, MetadataCache, DataDirectoryResolver}.cpp` and
`GuiUtils::GetProductDisplayString()` are now **thin `wxString`↔`std::string`
adapters that delegate to `darauble::core::`**. Public GUI signatures are unchanged,
so all existing GUI call sites compile untouched. `gui/utils/SettingsManager.hpp` no
longer holds a `wxConfig`. `gui/CMakeLists.txt` links `core`.

### `garmin-shell` (ncursesw TUI) — `src/shell/`

Gated behind `OPT_BUILD_SHELL` in the top-level `CMakeLists.txt` (detects `ncursesw`
via pkg-config). Structure:

- **`ActivityScanner`** — recursive `*.fit` scan; fast path via `MetadataCache`,
  slow path via `SessionScanner` (LIST mode) + cache write preserving the user name.
  Sorted newest-first. Mirrors the GUI's activities scan loop.
- **`TreeModel`** — left-pane tree in two modes: Folder (directory hierarchy, with
  intermediate nodes) and Time (Year/Month/Day/Hour). `Matches()` filters the list
  for a selected node, mirroring `FileTreePanel` + `MainFrame::OnTreeSelection`.
- **`core::DetailsBuilder`** (`src/core/DetailsBuilder.*`, shared with `garmin-edit show
  activities --details`) — F3 details via `SessionScanner` DETAILS mode, formatted into
  the same four subpanels as the GUI: Activity, Training Details, Other Metrics,
  Devices (textual only; no graphs/map). `FormatText()` is the plain-text form.
- **`EditorOps`** — wx-free Product/Sport/GPX/Rename operations mirroring the GUI's
  apply logic (see cache policy below).
- **Product Editor** (F4 → Product Editor, `App::ProductEditor`): a list of manual
  entry, "Add product to favorites...", then the favorites (current one marked).
  Enter on a favorite uses its ID; Ins adds (ID prefilled with the current one +
  name, duplicate IDs rejected like the GUI), Del removes (the GUI has no remove).
- **Shorten Activity** (F4 → Shorten Activity, `ShortenScreen.cpp`, `App::ShortenEditor`):
  a full-screen editor over `core::ActivityShortener`. The speed graph is drawn with
  eighth-block characters (one column = the fastest sample of its time slice), the removed
  part is `░`/dimmed, the new start/end are dotted `┆┊` lines. Keys: Tab/↑↓ choose start or
  end, ←→ ±1 s, PgUp/PgDn ±10 s, Home/End min/max, Enter types a time, `r` reset, `s` save
  (`SaveFileDialog`, never over the original), Esc closes. It initializes its own color
  pairs (31-34). No track is drawn (impossible in a terminal).
- **`Dialogs`** — modal ncurses message/confirm/input/list dialogs.
  `FileDialog.cpp` holds the MC-style browser behind `SaveFileDialog` (directory
  list + Name field, same-extension files shown dimmed, overwrite confirm) and
  `ChooseDirectoryDialog` (F9 → Open Directory; `[.]` selects the current dir).
  Keys: TAB/Shift-TAB focus, Enter open, BkSp/← up, letter quick-search, F7 new
  dir, F8 hidden toggle; a path/`~` typed in the field navigates. The save dialog
  remembers directories per purpose using the same settings keys as the GUI
  (`/last_directory/fit_save`, `/last_directory/gpx_export`).
- **`App`** — main loop and layout: two panes (Folder/Time selector + tree on the
  left; Date/Name/Sport list, or the details view, on the right); TAB cycles
  Selector→Tree→List; arrows/PgUp/PgDn/Home/End/Enter navigate; F1 Help, F2 Rename
  (metadata only), F3 View, F4 Edit (Product/Sport/Shorten), F5 GPX, F9 Menu, F10 Quit; MC-
  style F-key hint bar at the bottom. Mouse: click to select, double-click to view,
  clickable F-key bar. `KEY_RESIZE` triggers relayout.
- **`main.cpp`** — loads `data/sports-metadata.json` (Sports + Flags) via
  `DataDirectoryResolver`; resolves the start directory (first non-switch arg →
  last-used from settings → CWD); saves the current directory on exit. A hidden
  `--selftest <dir>` mode exercises scan→list→tree→details non-interactively for
  automated verification.

### Cache policy in editors (mirrors the GUI exactly)

The GUI does **not** eagerly rewrite `.meta` after a Product or Sport edit; it relies
on **lazy checksum invalidation**: the FIT edit changes the file's CRC, so
`IsCacheValid` detects the cached `checksum` as stale on the next scan and rebuilds
the `.meta` (preserving the user name). `garmin-shell` mirrors this — after a
successful in-tree edit it rescans the affected file; files saved outside the current
tree simply get a `.meta` when first scanned. F2 rename touches only the `.meta`
name, never the FIT.

### ncurses + `std::cout`/`std::cerr` gotcha (important)

The shared parsers/scanners emit debug traces via `std::cout`/`std::cerr` (e.g.
`BinaryScanner::scan: ...`, MET calculation lines). In a full-screen curses app these
corrupt the display, so `App::InitCurses()` swaps the `std::cout`/`std::cerr`
**stream buffers** (`rdbuf`) to a null sink and restores them in `EndCurses()`.

**Do NOT** silence this by redirecting the `STDOUT_FILENO`/`STDERR_FILENO` *file
descriptors* to `/dev/null`: ncurses draws to the stdout fd, so stealing it leaves
the screen completely blank (the program appears to hang while running normally
underneath). Only the C++ stream buffers may be redirected; the fd must stay intact.
(See `data/../src/shell/App.cpp`; this bug was hit and fixed during initial bring-up.)

### Tests

`src/core/test-core-settings.cpp` and `src/core/test-core-metadata.cpp` are standalone
executables (same convention as `test-activity-writer`) built with the tree. They
cover the wx↔STL connectivity contract:

- INI round-trip; reading a file laid out exactly like the live `~/.garmin-disconnect`
  (root keys before sections, `[FavoriteProducts/ProductN]` nested groups); **unknown-
  key/section preservation** across a load/save cycle; `SettingsManager` via an
  overridden path.
- `.meta` checksum extraction (last 2 bytes LE); Save→Load round-trip; on-disk format
  (header comments, fixed key order, Unix EOL); reading a `.meta` written in the wx
  format; `preserveName`/`flags` behaviour.

Run: `./test-core-settings && ./test-core-metadata && ./test-core-shortener && ./test-core-track &&
./test-core-compress && ./test-core-snapshot` from the build directory (all print `ALL PASSED`; the last four
are described under "Shorten Activity", "Replace Track / Move Track", "Compressed FIT files" and
"Health Snapshot").

### Build

```bash
# Everything (GUI needs wxWidgets + Mapnik + OSMScout + Cairo/Pango):
cmake -B build && cmake --build build

# TUI only, without the heavy GUI dependencies:
cmake -B build -DOPT_BUILD_GUI=OFF -DOPT_BUILD_SHELL=ON && cmake --build build

# Run:
./build/garmin-shell [directory]
./build/garmin-shell --selftest <directory>   # non-interactive data-path check
```

`libncursesw-dev` (wide-character ncurses, for UTF-8 activity/sport names) is the only
new dependency, guarded behind `OPT_BUILD_SHELL`.

## `garmin-edit` CLI conventions (switch-based arguments)

**Date Implemented**: 2026-10-14

All `garmin-edit` commands parse their arguments with `CommandArgsParser`
(`src/command-args/`), started at `argv[3]` (`garmin-edit <action> <command> ...`).
Optional and mode-selecting arguments are `--switches` (`--name value`, `--name=value`,
`-n value`, `--` ends switches); only files are positional. The old positional forms
were removed (breaking change, see CHANGELOG `[Unreleased]`).

- **`src/editor/CliUtils.hpp`**: `makeParser()` (positionals allowed, errors returned
  instead of printed, `--help/-h` defined), `parseCommand()` (parse + exact positional
  count), `wantsHelp()` (`help` keyword, `--help`, `-h`), `splitList()` for `"a|b|c"`.
- Each command exposes a pure `parseXxxArgs(argc, argv, error) -> std::optional<XxxOptions>`
  in its header, so parsing is testable without files. Keep this pattern for new commands.
- **`show activities`** (`ActivitiesCommand`): default mode is the old `ActivityHandler`
  path (output unchanged). `--meta` / `--fields` go through `buildActivitiesTable()`:
  `.meta` values via `core::MetadataCache::ReadMetaValues()` when the checksum is valid,
  otherwise computed in memory (`SessionScanner` + `ActivityDisplayBuilder` +
  `MetadataCache::ToKeyValues()`, keeping a stale sidecar's `name`/`flags`). It must
  **never write** `.meta` files. Session field values come from `SessionFieldScanner`
  (`src/parsers/session-field-scanner.*`, first session only, INVALID → `-`).
  `--details` (`buildActivitiesDetails()`) prints `core::DetailsBuilder::FormatText()` per file
  (sorted by path, name from the `.meta`, even a stale one); it silences the parsers' debug
  traces by swapping the `std::cout`/`std::cerr` rdbuf while building, and cannot be combined
  with `--meta`/`--fields`/`--list-fields`.
- `formatFieldValue()` / `writeFieldValue()` in `print-scanner.*` are the shared field
  formatters. `writeFieldValue()` writes into the caller's stream and must keep
  `show message` output byte-identical (the stream's precision state carries over
  between fields, e.g. after `--degrees`); `formatFieldValue()` uses full precision.
- `garmin-edit` links `command-args`, `core` and `utils` (`SessionScanner` needs
  `utils`); the `editor` library links `command-args` and `core` itself because the GUI
  and the shell link `editor` too.
- **Tests**: `./test-garmin-edit [<dir with *.fit + *.meta> [<temp root>]]` (prints
  `ALL PASSED`). The data tests compare `--meta` rows with the `.meta` files and
  `--fields` rows with the Garmin SDK decoder (`fit::Decode`), and assert the data
  directory is unchanged (snapshot of names/sizes/mtimes).
- `replace shorter` is the model for a command that rewrites the file structure: it works
  on `core::ActivityShortener`, not on scanners (see "Shorten Activity" below).
- `src/garmin-edit-completion.sh` knows each command's switches, which switches take
  values, and the file type of each positional argument.

## Shorten Activity (`ActivityShortener`)

**Date Implemented**: 2026-11-18

Cuts the beginning and/or the end off a single-session activity (e.g. a timer left
running while driving home). Front-ends: `garmin-edit replace shorter`
(`src/editor/ShorterCommand.*`), the GUI's Editor tab (`src/gui/panels/shorten/`), the
TUI (`src/shell/ShortenScreen.*`). The logic is wx-free in `src/core/ActivityShortener.*`.

**Approach: slice and copy.** The output is assembled from the original bytes, not rebuilt
with `BinaryBuilder`, so unknown messages and developer fields survive. `run()` copies the
file into an in-memory `BinaryMapper` (the `BinaryMapper(const uint8_t*, size_t)`
constructor), patches fields in place with its `write()` functions, then concatenates the
kept records. Definitions are emitted lazily, right before the first kept message that uses
them (tracked per local message type). `dataSize`, the header CRC (if present) and the file
CRC are rewritten. `run()` without an output path is a dry run (the GUI/TUI call it on every
change; the bytes are available through `output()`).

**Rules** (what the file layout taught us; the sample is a Forerunner/Venu style file):
- The summary messages (`session`, `lap`, `activity`, `time_in_zone`) may sit at the
  *start* of the file, and their `timestamp` fields may hold the activity *start* (not the
  end). Never use `lap.timestamp` as the lap end: use `start_time + total_elapsed_time`.
- Messages are in three regions: header (before the first `record`, always kept), body
  (first record up to the final timer stop event) and the tail (final stop event and
  everything after it).
- A message type is a "series" if it occurs at least 3 times in the body and is not
  structural/event/device_info. Timed series messages are kept by `timestamp`, untimed
  ones (e.g. `gps_metadata`, unknown 233, which carry no timestamp) by their position in
  the stream, between the first timed series message at/after the new start and the first
  one after the new end. Their order within a second is loose, so the cut is accurate to
  about a second.
- Tail: if the end is cut, series messages after the final stop (the "pause tail") are
  dropped; only the stop event and the last `device_info` block stay, moved to the new end.
  If only the start is cut, the tail is left alone.
- Timestamps are remapped by `mapTs()`: values after the new end become the new end, values
  between the old start and the new start become the new start, anything else is unchanged.
- Laps are kept when they overlap the window by more than 0.5 s, trimmed at the window
  edges, renumbered (`message_index`, and the `reference_index` of their `time_in_zone`
  messages). The last lap of an end cut gets `lap_trigger = session_end`.
- Recomputed from the records in the window (only fields that exist and are valid in the
  original): start/elapsed/timer time (pauses from timer events are excluded from the timer),
  distance (record distances are rebased if the start is cut), start/end position, bounding
  box, avg/max speed (average = distance / timer time), heart rate (time weighted average),
  altitude. **Not recomputed** (Garmin's algorithms are unknown; the full-file recalculation
  did not match): calories, `total_cycles`, ascent/descent, time in zones, cadence and power
  averages, training load/effect, the `140` physiological metrics, `file_id.time_created`.
- Rejected: several sessions, compressed timestamp headers, no records, end not after start,
  nothing to cut. Times are rounded to whole seconds; an end at or after the full length
  means "no end cut".

**BinaryMapper fixes made for this** (they affect every scanner): `readU32`/`readU64`
advanced the offset by 2 and `readU64` sign-extended; developer field offsets were wrong;
`devFieldCount`/`headerParsed`/`dataParsed` were uninitialized; the definition lookup used
an unsigned counter. `FitDefinitionMessage::byteSize` and `FitDataMessage::byteSize` give the
size of a record in the file.

**Tests**: `./test-core-shortener [<fit>]` (default `../tmp/2026-11-18-07-44-52.fit`, skipped
if missing). It checks time parsing, the mapper readers, and the end/start/both cuts by
decoding the output with the Garmin SDK (`fit::Decode`), including the expected numbers for
the 33:58 cut (628 records, 6 laps, 2612.16 m, max speed 1.82 m/s). Argument parsing is in
`test-garmin-edit`.

**GUI**: `ShortenEditorPanel` (entries, buttons, before/after table, Save As) with
`ShortenSpeedPanel` (speed graph, draggable markers, grayed cut area) and
`ShortenTrackPanel` (track without a map, fixed scale, removed part dotted gray). It is
embedded as the third box of `ProductEditorPanel`, which calls `SetFile()`/`Clear()`. The end
entry holds the full length text by default; that exact text means "no end cut".

## Replace Track / Move Track (`TrackReplacer`)

**Date Implemented**: 2026-11-29

Replaces the GPS track of an activity with a GPX track and/or moves it elsewhere on the
globe. Front-ends: `garmin-edit replace gpx` (`src/editor/GpxCommand.*`), the GUI's Editor
tab (`src/gui/panels/track/`, 4th box of `ProductEditorPanel`), the TUI
(`src/shell/TrackScreen.*`, F4 > Replace Track). The logic is wx-free in
`src/core/TrackReplacer.*` (it replaced the old in-command code; `CoordinateReplacementScanner`
is no longer used by it).

- **Patch in place**: an in-memory `BinaryMapper` copy; only position fields are written
  (record 0/1, session 3/4/38/39 + nec/swc 29-32, lap 3-6 + nec/swc 27-30), then the file CRC.
  `run()` without an output path is a dry run (GUI/TUI call it on every change).
- **Mapping**: a record's `distance` selects the point on the source track. Simple mode = the
  first GPX point at or after it (the old behaviour); `advanced` = great-circle interpolation at
  exactly that distance. A record without a valid distance keeps the last one; if no record has
  a distance the track is spread by time (or record index).
- **Summaries**: session/lap start/end/nec/swc are recomputed from the new record positions in
  `[start_time, start_time + total_elapsed_time]` (never `timestamp`), for fields that exist.
  Session-only mode sets just the session start/end to the source ends (records untouched).
- **Move** (`geo::SphereMove`): rotation R = Frame(to)·Frame(from)ᵀ, Frame = local east/north/up
  unit vectors as columns. It maps the start onto the target and the local north onto the local
  north, and is an isometry, so shape, size and heading are kept exactly (a naive lat/lon shift
  stretches east-west by cos(φ_old)/cos(φ_new)). The source is the GPX (moved before mapping), or
  without a GPX the activity's own records (session-only: the session start/end).
- **CLI**: `--move LAT LON` takes two values, which `CommandArgsParser` cannot do and negative
  values look like switches, so `parseGpxReplaceArgs()` extracts `--move`/`-m`/`--move=LAT,LON`
  from argv before running the parser. With `--move`, 2 positionals (FIT, new FIT) are allowed.
  `geo::parseLatLon()` accepts `lat, lon`, `lat lon`, `lat;lon`, `33.9S 18.4E`, decimal commas.
- **GUI/TUI**: Advanced is on by default (reset for each activity and by Reset). Save As never
  overwrites the original. GPX open dialogs remember `/last_directory/gpx_import`. The TUI draws
  the tracks with Braille dots (`BrailleCanvas`, 2x4 dots/cell, color pairs 35-39) and has
  `dialogs::OpenFileDialog` (a `FileBrowser` OpenFile mode).

**Tests**: `./test-core-track` (prints `ALL PASSED`): coordinate parsing; the move keeps all
pairwise distances and bearings (equator, southern hemisphere, near the pole, across the date
line); synthesized FIT/GPX files (via `writers`) checked with the Garmin SDK decoder for own-track
moves, session-only, simple/advanced GPX mapping, moved GPX, laps/session/bounding boxes and
errors. Argument parsing for `--move` is in `test-garmin-edit`.

## Compressed FIT files (`.fit.7z`)

**Date Implemented**: 2026-12-08

`x.fit.7z` is a 7-Zip archive with the single entry `x.fit`. The logic is wx-free in
`src/compression/FitArchive.*` (lib `fit-archive`, namespace `darauble::core`, libarchive only), which
sits **below `parsers`** (parsers link it PUBLIC) because `BinaryMapper` reads/writes through it.
libarchive is a mandatory dependency of every tool (`pkg_check_modules(LIBARCHIVE REQUIRED libarchive)`
in the top-level CMakeLists).

- **Transparency**: `ReadFitBytes()`/`WriteFitBytes()` decide by the name (`.fit.7z`, case-insensitive).
  `BinaryMapper(path)`, `BinaryMapper::save()`, `BinaryWriter::save()`, `ActivityShortener`,
  `TrackReplacer` use them, so any new code that opens a FIT file must go through `BinaryMapper` or
  `ReadFitBytes()` (never a raw `ifstream`), and output names ending with `.fit.7z` are compressed.
- **Sidecar**: `MetadataCache::GetMetaFilePath("x.fit.7z")` is `x.meta` (strip `.7z` first), and
  `GetFitChecksum()` is the CRC of the *uncompressed* content (`FitContentChecksum()`, memoized per
  path+size+mtime so folder clicks in the GUI do not decompress again). Compressing therefore keeps the
  `.meta` valid. GUI panels must use `MetadataCache::GetMetaFilePath()`, not `wxFileName::SetExt`.
- **Startup without decompression**: the `.meta` of a `.fit.7z` also holds `compressed_size` and
  `compressed_mtime` (seconds) of the archive. When they match `stat()`, `IsCacheValid()` trusts the cached
  `checksum` without decompressing (compressed files are practically never modified); otherwise it falls back
  to the CRC. `SaveToCache()` writes them; `IsCacheValid(path, true)` (used only by the GUI/TUI scans) adds or
  refreshes them when the CRC still matches, so archives compressed before this existed are decompressed once;
  every compress front-end calls `StampCompressed()` after `CompressFitFile()`, which seeds the checksum memo
  (no extra decompression). Read-only callers (`show activities`) use the default and never write.
- **Load progress**: the GUI loads the last directory with `CallAfter` *after* the frame is shown (it used
  to scan inside the `MainFrame` constructor, so nothing was visible until the scan ended).
  `gui/utils/ScanProgress` is a stack object around `LoadDirectory`'s `RefreshAllPanels()` (and the switch to
  the Time tree); it counts the FIT files (same rules as the scans: non-hidden) and the scans call the static
  `ScanProgress::Step(name)` per file (a no-op without an active one, e.g. folder clicks). The
  `wxProgressDialog` appears only after 500 ms, updates every 50 ms, has no Cancel. The TUI does the same in
  `App::ScanWithProgress()` (`ActivityScanner::Scan`'s progress callback, `ProgressBox(..., cancellable=false)`).
- **Names**: use `FitStem()`/`FitExtensionOf()` for derived names (`x-shorter.fit.7z`, `x.gpx`), not
  `stem()`/`GetName()` (they give `x.fit`). Scans use `IsFitPath()` (`.fit` or `.fit.7z`);
  `DirectoryScanner` filters are now file-name *suffixes* (`{".fit", ".fit.7z"}`).
- **Compression**: libarchive 7zip writer, LZMA1 level 9, PPMd also tried and the smaller kept (LZMA
  wins on FIT data; within 0.2 % of `7z -mx9`). libarchive cannot tune lc/lp/pb.
- **`CompressFitFile()`**: refuses `.fit.7z`, non-`.fit` and an existing target; verifies in memory,
  writes a hidden `.x.fit.7z.part-<pid>`, reads it back and verifies again, keeps the mtime, moves it in
  with `renameat2(RENAME_NOREPLACE)` (link+unlink fallback), then removes `x.fit`.
- **Other paths**: `RenameFitToDate` keeps `.fit.7z`; `DownloadPlanner::ScanLocalFits` compares the
  uncompressed size/CRC and `NextFreeName` treats a name as taken if its `.fit.7z` exists;
  `DownloadSession::Install` keeps a replaced `.fit.7z` compressed.
- **CLI**: `garmin-edit replace compress <fit>...` (`src/editor/CompressCommand.*`,
  `parseCompressArgs()`); the completion script knows `rawfit...` (repeating kind) and offers
  `*.fit.7z` for `fit` positionals.
- **GUI**: `gui/utils/CompressActions.*` (single file, folder with progress). The marker 📚︎
  (`kCompressedMarker`, U+1F4DA U+FE0E) is appended to list column 0 after a space; the column-0
  painter draws the icon with the icon font and the marker with the normal font. Compress posts
  `EVT_ACTIVITY_FILES_CHANGED` to the frame; `MainFrame::OnActivityFilesChanged` reloads the list and
  the calendar (`CalendarPanel::ReloadActivities`) and keeps the selection/current path (`x.fit` ->
  `x.fit.7z`). *Tools > Compress...* uses the selected folder (else the root), recursively.
- **TUI**: a 3-cell marker column before Date in `App::DrawList`; context menu `App::ActContextMenu`
  (right click on a row, Shift-F10 = `KEY_F(22)`); F9 > File: Compress / Tools: Compress...
  (`DownloadTargetDir()` = selected folder); `ReloadKeepingSelection()` after compression. The save
  dialog lists `.fit` and `.fit.7z` together.

**Tests**: `./test-core-compress` (prints `ALL PASSED`): path helpers, in-memory round trips, in-place
compression of a synthesized activity (mtime, no part files, refusals), `.meta` validity and name/flags
across compression, `BinaryMapper` load/save, broken archives, rename to date, `FindUncompressedFits`,
`DirectoryScanner` suffixes, and, when the `7z` tool is installed, interoperability both ways. The FIT
synthesizer is in `test-core-compress-fit.cpp` because `binary-writer.hpp` and `binary-mapper.hpp` both
define `FitFileHeader` (they cannot be included in one translation unit). `test-connect` covers the
planner with `.fit.7z`, `test-garmin-edit` covers `parseCompressArgs`.

## Versioning

**Date Implemented**: 2026-12-13

All programs (`garmin-edit`, `garmin-shell`, `garmin-disconnect`, `garmin-rename-files`,
`garmin-points-visited`, later `garmin-qt`) share one version, set only in the top-level
`CMakeLists.txt`: `project(... VERSION x.y.z)` + `GARMIN_VERSION_SUFFIX`. CMake generates
`build/generated/garmin-version.hpp` from `src/garmin-version.hpp.in`
(`GARMIN_FIT_UTILITIES_VERSION_STRING`, on the include path of every target);
`src/gui/version.hpp` includes it. `garmin-shell --version` prints it.

**Policy until the Qt6 GUI is complete**: every new feature raises the patch number and keeps
the `-b` suffix (1.3.2-b, 1.3.3-b, ...); each step is committed and tagged `dev/<version>`
(e.g. `dev/1.3.2-b`). Tags are not pushed.

## Health Snapshot (sport 60)

**Date Implemented**: 2026-12-13 (1.3.2-b)

A 2-minute measurement (heart rate, HRV, Pulse Ox, stress, respiration), not a sport.
`HealthSnapshotScanner` (`src/parsers/health-snapshot-scanner.*`) reads it; values absent from
the session (min heart rate, min stress, anything missing) are computed from the records; NaN
means absent. Field facts (verified on an Enduro 3 file, the records are one per second):

- session: 16/17 avg/max HR, 194 `avg_spo2`, 195 `avg_stress`, 197 `sdrr_hrv`, 198 `rmssd_hrv`
  (all uint8), 169/180/170 enhanced avg/min/max respiration (uint16, scale 100), and the
  undocumented **201 = max stress, 227/228 = min/max SpO2** (uint8, named `+max_stress`,
  `+min_spo2`, `+max_spo2` in `fit_profile_ext.cpp`). 189/190 (uint16, 3800/3200) look like
  max/avg stress x100; not used.
- record: 3 HR, 116 `current_stress` (uint16, scale 100), 108 `enhanced_respiration_rate`
  (uint16, scale 100), undocumented **133 = SpO2 %** (uint8, `+spo2`; 255 for the first seconds
  while the sensor settles). 136 repeats the HR, 135 (0-32) and 143 (always 11) are unknown.
- Training effect, exercise load, sweat loss, calories in the file are meaningless here.

Front-ends: `core::DetailsBuilder` builds Heart Rate / HRV / Pulse Ox / Stress (with
`StressLevelName()`: Rest 0-25, Low 26-50, Medium 51-75, High 76-100) / Respiration / Devices
sections; `DetailsSection::series` + `measure` give the TUI its colored sparklines (color pairs
40-44), `FormatText()` ignores them. The wx GUI keeps its plain boxes: column 1 "Health Snapshot"
with the values, column 2 "Measurement" with the times only, column 3 and Export to GPX hidden,
plus three `MetricGraphPanel` graphs (Pulse Ox, Stress, Respiration; a configurable line graph of
a `RecordPoint` member) shown only for snapshots. `RecordPoint` has `spo2`, `stress`,
`respiration` (NaN = none). The look of the future Qt GUI is in `mockups/` (see its README).

**Tests**: `./test-core-snapshot` (synthesized snapshot and run, `.fit` and `.fit.7z`; synthesizer
in `test-core-snapshot-fit.cpp` for the same `FitFileHeader` reason as `test-core-compress`).

## Active Calories (session field 196)

**Date Implemented**: 2026-10-14

Garmin Connect's "Active Calories" is not stored directly. The session message carries
an undocumented `uint16` field **196 = resting calories** (the BMR part, ~1.3 kcal/min),
so **Active = `total_calories` (11) − field 196**. Verified on the 2026-10 export
(e.g. 2026-10-14-05-15-48.fit: 794 − 94 = 700, as shown by Connect). Laps have no
field 196. It is named `+resting_calories` in `fit_profile_ext.cpp`, read in DETAILS
mode into `SessionData::restingCalories` (summed across sessions only if all have it),
and `SessionData::getActiveCalories()` (-1 when missing) feeds the "Active Calories"
row in both the GUI and TUI details views.

## Garmin Connect Personal API download

**Date Implemented**: 2026-11-13. API facts, design notes and open items: `HANDOVER.md`.

### Layout
- **`src/core/FitNaming.*`** — shared date naming: `ReadFitFileId()` (file_id type +
  time_created), `DateBaseName()`/`DateFileName(t, suffix)` (LOCAL time,
  `YYYY-MM-DD-HH-MM-SS[-NN].fit`), `RenameFitToDate()` (never overwrites; renames the
  `.meta`/`.fit.meta` sidecar too). `garmin-rename-files` (`src/rename-files/`) is now
  only a CLI front-end over it.
- **`src/connect/`** (lib `connect`, links core + libcurl + libzip; jsoncpp via metadata):
  - `HttpClient` — `IHttpClient` interface + `CurlHttpClient`. Tests use a mock.
  - `PersonalApiClient` — key→token exchange, paginated activity list, original download.
  - `ZipExtract` — first `*.fit` from the downloaded ZIP (libzip, in memory).
  - `DownloadPlanner` — pure logic: `ScanLocalFits` (one level), `NewestCreated`,
    `ComputeDateRange`, `Classify` (Identical = same time_created+size+CRC; same
    time_created otherwise = Conflict), `NextFreeName` (a name is taken if the `.fit`
    or its `.meta` exists).
  - `DownloadSession` — `Prepare()` (download + classify into a private
    `mkdtemp` dir under the OS temp dir; target untouched) then `Commit()` (stage FIT +
    `.meta` in temp, copy to a hidden `.<name>.part-<pid>` next to the target, then
    `renameat2(RENAME_NOREPLACE)` — link+unlink fallback; plain rename only for an
    explicit ReplaceExisting). Temp dir removed in the destructor.
- GUI: `src/gui/dialogs/GarminDownloadDialog.*` (`RunGarminDownload()`), 🗘 button
  (`ID_DownloadGarmin`) next to ◀ ▶, *File → Download from Garmin Connect…* (F6).
  Default folder = folder selected in the tree (`MainFrame::m_selectedFolder`), else root.
- TUI: `App::ActDownload()` (F6, F-key bar, F9 menu), `dialogs::ProgressBox`
  (non-blocking, ESC cancels). `garmin-shell --download <dir> <YYYY-MM> [--full]` is the
  non-interactive mode (conflicts kept).

### Rules
- API key only via `core::SettingsManager::{Set,Get}PersonalApiKey()` (`[PersonalAPI]
  ApiKey`; whitespace stripped, empty deletes, settings file chmod `0600`). Never log the
  key or the token; `PersonalApiClient` redacts both from error messages.
- Auth: `POST /personalapitoken-service/personal-api/personal-api-key/token` with
  `Authorization: ApiKey <key>` returns the JWT as **text/plain** (24 h). Data calls:
  `Authorization: Bearer <token>`. 401 → re-auth once; 429 → wait Retry-After (≤60 s)
  once; then report.
- Never overwrite/modify existing `.fit`/`.meta` except on an explicit ReplaceExisting
  (then the `.meta` gets the Connect name and keeps the old `flags`).
- Names follow the FIT `time_created`, **not** Connect's `startTimeLocal` — they differ
  for some activities (seen: 06:06:17 in Connect vs `2026-11-08-08-06-38.fit`).
- The Connect "original" download is byte-identical to the file copied from the watch
  (verified on 2026-10-14 activities), so Identical detection is reliable.

### Tests
`./test-connect` (prints `ALL PASSED`): naming/rename, ZIP extraction, planner, date
ranges, API client vs. mock HTTP (token forms, pagination, 401/429/404/network,
redaction), full sessions in temp dirs (identical/new/conflict, every conflict choice,
`-NN` suffixes, orphan `.meta` occupying a name, only-newer ranges, cancel, temp cleanup,
a file appearing between Prepare and Commit). FIT files are synthesized with the
`writers` lib; no user data and no network are used.

## References

- Garmin FIT SDK: https://developer.garmin.com/fit/protocol/
- FIT Protocol Specification
- fit_profile.hpp - Generated message/field definitions
- fit_profile.cpp - Generated profile data
- GPX to Course conversion, waypoint types: https://github.com/googol42/GpxToFitConverter
- Garmin Connect Icons Font: data/connect-icons.ttf (Unicode sport icon glyphs)
- for debug only use std::cout or printf: never wxLog***, that impedes GUI testing!