#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <functional>

/**
 * ActivityRenamer provides a reusable interface for renaming activities.
 *
 * Handles showing the rename dialog, updating the metadata cache, and
 * notifying the UI of changes.
 */
class ActivityRenamer {
public:
    /**
     * Show a rename dialog for an activity.
     *
     * @param parent Parent window for the dialog
     * @param fitFilePath Path to the FIT file
     * @param currentName Current activity name
     * @param onRenamed Callback function called when rename succeeds (receives new name)
     * @return true if renamed successfully, false if cancelled or error
     */
    static bool RenameActivity(wxWindow* parent,
                               const wxString& fitFilePath,
                               const wxString& currentName,
                               std::function<void(const wxString&)> onRenamed = nullptr);

private:
    /**
     * Update the metadata cache file with new name.
     *
     * @param fitFilePath Path to the FIT file
     * @param newName New activity name
     * @return true if successfully updated
     */
    static bool UpdateMetadataCache(const wxString& fitFilePath, const wxString& newName);
};
