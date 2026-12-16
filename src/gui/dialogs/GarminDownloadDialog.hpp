#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/spinctrl.h>

#include <vector>

#include "DownloadSession.hpp"

/**
 * Garmin Connect Personal API download — GUI front-end over
 * darauble::connect::DownloadSession (the same engine garmin-shell uses).
 *
 * RunGarminDownload() drives the whole flow: options dialog -> progress
 * (cancellable) -> conflict resolution -> install -> report.
 * Returns true when files were added/replaced (caller should refresh).
 */
bool RunGarminDownload(wxWindow* parent, const wxString& defaultFolder);

// Options: folder (+ "Remember this folder"), month (year + month), mode.
// `treeFolder` is the folder selected in the hierarchy tree; it is used when the
// folder is not remembered (and as the fallback if the remembered one is gone).

class GarminDownloadDialog : public wxDialog {
public:
    GarminDownloadDialog(wxWindow* parent, const wxString& treeFolder);

    darauble::connect::DownloadRequest GetRequest() const;

private:
    void OnBrowse(wxCommandEvent& event);
    void OnOK(wxCommandEvent& event);
    void OnRememberToggled(wxCommandEvent& event);

    wxString m_treeFolder;
    wxTextCtrl* m_folderCtrl;
    wxCheckBox* m_rememberCheck;
    wxChoice* m_monthChoice;
    wxSpinCtrl* m_yearCtrl;
    wxRadioBox* m_modeBox;
};

// One row per conflict: keep existing / replace / keep both.
class GarminConflictDialog : public wxDialog {
public:
    GarminConflictDialog(wxWindow* parent, const std::vector<darauble::connect::DownloadItem*>& conflicts,
                         const wxString& targetDir);
    void ApplyChoices();

private:
    std::vector<darauble::connect::DownloadItem*> m_conflicts;
    std::vector<wxChoice*> m_choices;
};
