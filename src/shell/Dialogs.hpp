#pragma once

#include <string>
#include <vector>

struct _win_st;  // ncurses WINDOW (kept out of this header)

namespace garmin_shell {

/**
 * Small modal ncurses dialogs used across the TUI. All are drawn centered over
 * the current screen and restore the display on return (caller repaints).
 */
namespace dialogs {

// Message box with an OK prompt. Multi-line text (split on '\n') supported.
void MessageBox(const std::string& title, const std::string& text);

// Yes/No confirmation. Returns true for Yes.
bool Confirm(const std::string& title, const std::string& text);

// Single-line text input. Returns true if accepted (Enter), false on ESC.
// `value` is in/out (prefilled + edited result).
bool InputBox(const std::string& title, const std::string& prompt, std::string& value);

// Multi-line, character-wrapped text input for long single-line values (e.g. the
// 134-char Personal API key). `lines` visible rows; scrolls if longer. Enter = OK,
// ESC = Cancel, Up/Down move by one wrapped row, Ctrl-U clears.
bool InputBoxWrapped(const std::string& title, const std::string& prompt, std::string& value,
                     int lines = 5);

// Non-blocking progress window. Update() redraws and returns false once the
// user pressed ESC (cancel request). Closed in the destructor.
class ProgressBox {
public:
    // `cancellable` = false: no "ESC = Cancel" line, ESC is ignored.
    explicit ProgressBox(const std::string& title, int width = 70, bool cancellable = true);
    ~ProgressBox();
    ProgressBox(const ProgressBox&) = delete;
    ProgressBox& operator=(const ProgressBox&) = delete;
    bool Update(const std::string& message, int done, int total);
private:
    _win_st* m_win = nullptr;
    std::string m_title;
    bool m_cancellable = true;
    bool m_cancelled = false;
};

// Choose one item from a list. Returns selected index, or -1 on ESC.
// `initial` selects the initially highlighted row. `hint` replaces the default
// key-hint line. Any key in `extraKeys` also closes the list (returning the
// highlighted index); the key is reported via `pressedKey` (0 for Enter).
int ChooseFromList(const std::string& title, const std::vector<std::string>& items, int initial = 0,
                   const std::string& hint = "", const std::vector<int>& extraKeys = {},
                   int* pressedKey = nullptr);

// File-save dialog (MC-style browser, see FileDialog.cpp): a directory list to
// navigate, plus a Name field prefilled with `defaultFilename`. Files with the
// same extension as `defaultFilename` are listed for reference. Starts in the
// remembered directory (settings key), else `fallbackDir`; on accept remembers
// the chosen directory back into the same key. Asks before overwriting.
// Returns the chosen path, or "" on cancel.
std::string SaveFileDialog(const std::string& title,
                           const std::string& settingsDirKey,
                           const std::string& defaultFilename,
                           const std::string& fallbackDir);

// File-open dialog using the same browser: lists directories and the files with
// `extension` (e.g. ".gpx"); Enter on a file opens it, a path can be typed in the
// Name field. Remembers the directory under `settingsDirKey` like SaveFileDialog.
// Returns the chosen path, or "" on cancel.
std::string OpenFileDialog(const std::string& title,
                           const std::string& settingsDirKey,
                           const std::string& extension,
                           const std::string& fallbackDir);

// Directory chooser using the same browser (directories only). Returns the
// chosen directory, or "" on cancel.
std::string ChooseDirectoryDialog(const std::string& title, const std::string& startDir);

} // namespace dialogs
} // namespace garmin_shell
