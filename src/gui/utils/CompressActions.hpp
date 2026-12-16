#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

// Sent (queued) to the top-level frame after activity files were renamed on disk
// (e.g. x.fit -> x.fit.7z), so the lists, the calendar and the cached selection
// can be refreshed. No payload.
wxDECLARE_EVENT(EVT_ACTIVITY_FILES_CHANGED, wxCommandEvent);

/**
 * GUI front-end of core::CompressFitFile() (x.fit -> x.fit.7z, verified, original
 * removed). Shared by the activity context menu (list and calendar) and by
 * Tools > Compress... in the main frame.
 */
class CompressActions {
public:
    // Compress one activity file. Errors are shown in a message box.
    // Returns true when the file was compressed.
    static bool CompressActivity(wxWindow* parent, const wxString& fitPath);

    // Compress every uncompressed *.fit in `directory` and its subfolders, after a
    // confirmation, with a cancellable progress dialog and a summary.
    static void CompressDirectory(wxWindow* parent, const wxString& directory);

    // Queue EVT_ACTIVITY_FILES_CHANGED to the top-level window of `w`.
    static void NotifyFilesChanged(wxWindow* w);
};
