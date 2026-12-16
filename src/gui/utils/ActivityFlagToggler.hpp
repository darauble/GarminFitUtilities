#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <string>
#include <vector>

/**
 * ActivityFlagToggler provides a reusable interface for updating an activity's flag list.
 *
 * Handles updating the metadata cache with a new flags list (replacing the whole list,
 * since callers already compute the desired end state before calling).
 */
class ActivityFlagToggler {
public:
    /**
     * Persist a new flags list for an activity.
     *
     * @param parent Parent window for error dialogs
     * @param fitFilePath Path to the FIT file
     * @param newFlags The full new list of flag IDs to persist
     * @return true if successfully updated
     */
    static bool SetFlags(wxWindow* parent,
                         const wxString& fitFilePath,
                         const std::vector<std::string>& newFlags);
};
