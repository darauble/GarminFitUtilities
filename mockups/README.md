# Mockups

Design references for the GUI revamp (the Qt6 `garmin-qt` application, and the Health
Snapshot details that also go into the wxWidgets GUI and `garmin-shell`).

| File | What |
|---|---|
| `gui-modern.html` | Interactive mockup: Activities (folder tree + list), Details of a Health Snapshot, Details of a run; light and dark theme. Open it in a browser from this directory (the sport icons load `../data/connect-icons.ttf`). URL hash selects a screen: `#v-list`, `#v-snap`, `#v-run`, add `,dark` for the dark theme. |
| `img/gui-*.png` | Screenshots of `gui-modern.html` (1360×960, Firefox headless). |
| `tui-health-snapshot.txt` | `garmin-shell` F3 view and `garmin-edit show activities --details` output for a Health Snapshot. |

The data are real: a Health Snapshot (2025-12-22 15:56, 121 one-second records) and a run
(2026-10-01 04:52, records downsampled to ~250 points), both from an Enduro 3. The list rows
and folder totals come from the 2026-10 folder (`garmin-edit show activities --meta`).

## Design rules (to carry into the implementation)

- **Palette**: one accent (`#3d63dd`) for selection and primary actions; neutral surfaces
  (`--bg`, `--surface`, `--surface-2`, `--border`) with a dark variant; text, muted and faint
  text colors. The CSS variables at the top of `gui-modern.html` are the reference values.
- **A fixed color per measure**, used for tiles, graphs and chips alike: heart rate `#e5484d`,
  HRV `#8e4ec6`, Pulse Ox `#0b8fe8`, stress `#f76b15`, respiration `#12a594`, speed/pace
  `#3e63dd`, elevation `#30a46c`, cadence `#d6409f`, calories `#e8a317`. HR zones Z1-Z5:
  gray, blue, green, amber, red. Sport colors come from `data/sports-metadata.json`.
- **Cards** (12 px radius, 1 px border, soft shadow) instead of framed boxes. Cards without
  data are not shown.
- **Metric tiles**: a colored strip on the left, an icon chip, the label, a large value with a
  small unit, a muted secondary line, an optional sparkline or scale.
- **Graphs**: a 2 px line in the measure's color over a gradient fill, a dashed average line
  labelled in the same color, light grid, gaps at pauses (no drops to zero). Toggles are chips.
- **Navigation**: a left rail with icons in groups (Browse / Edit / Tools, settings at the
  bottom) instead of nine text tabs; a top bar with back/forward, breadcrumbs, search and the
  Download button; a status bar.
- **Activity list**: a sport badge (icon font on a tint of the sport color), date with weekday
  and time below, bold name with the flag dot and the `7z` marker, right-aligned numbers,
  heart rate in red, the selected row with an accent bar.
- **Health Snapshot**: five tiles (Heart rate, HRV, Pulse Ox, Stress with Garmin's bands
  Rest 0-25 / Low 26-50 / Medium 51-75 / High 76-100, Respiration), four graphs over the
  2 minutes, Measurement and Devices cards. No map, no GPX export, no training fields.
