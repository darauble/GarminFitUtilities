#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <functional>
#include <string>
#include <vector>

struct ActivityDisplayData;

/**
 * ActivityContextMenu builds and pops up the single, shared right-click context menu
 * for an activity. Used identically by the Activity List and the Calendar view, so the
 * two are guaranteed to stay in sync (one function, two call sites).
 */
class ActivityContextMenu {
public:
    /**
     * Build and show the menu for a single activity, performing whichever action the
     * user picks (Open Containing Folder, Export to GPX, Compress, or toggling a flag).
     * Compress posts EVT_ACTIVITY_FILES_CHANGED to the top-level frame.
     *
     * @param parent Parent window (used for the popup, dialogs, and error messages)
     * @param activity The activity the menu applies to
     * @param onFlagsChanged Called with the new flags list after a successful flag toggle
     */
    static void Show(wxWindow* parent,
                     const ActivityDisplayData& activity,
                     std::function<void(const std::vector<std::string>&)> onFlagsChanged = nullptr);
};
