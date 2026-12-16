#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <memory>
#include <string>
#include <vector>

#include "TrackReplacer.hpp"
#include "TrackPreviewPanel.hpp"

// "Replace Track" editor: replace the activity's GPS track with a GPX track (the GUI
// front-end of `garmin-edit replace gpx`) and/or move the track to another place on the
// globe. The panel is a section of the Editor tab.
class TrackReplaceEditorPanel : public wxPanel {
public:
    TrackReplaceEditorPanel(wxWindow* parent);

    void SetFile(const std::string& filePath);
    void Clear();

private:
    void OnChooseGpx(wxCommandEvent& event);
    void OnClearGpx(wxCommandEvent& event);
    void OnOptionChanged(wxCommandEvent& event);
    void OnMoveToggled(wxCommandEvent& event);
    void OnMoveText(wxCommandEvent& event);
    void OnUseStart(wxCommandEvent& event);
    void OnReset(wxCommandEvent& event);
    void OnSave(wxCommandEvent& event);

    // Read the options, make a dry run and update the previews.
    void Recalculate();
    bool ReadOptions(darauble::TrackReplaceOptions& options, wxString& error);
    void UpdateControls();
    void SetStatus(const wxString& text, bool error);
    // The start of what is going to be moved: the GPX start, else the activity start.
    darauble::GeoPoint SourceStart() const;
    void ResetOptions();

    // GPX file
    wxTextCtrl* m_gpxPath {nullptr};
    wxButton* m_chooseGpxButton {nullptr};
    wxButton* m_clearGpxButton {nullptr};

    // Options (garmin-edit replace gpx --advanced / --session / --move)
    wxCheckBox* m_advanced {nullptr};
    wxCheckBox* m_sessionOnly {nullptr};
    wxCheckBox* m_move {nullptr};
    wxTextCtrl* m_moveEntry {nullptr};
    wxButton* m_useStartButton {nullptr};

    // Previews
    TrackPreviewPanel* m_currentPanel {nullptr};
    TrackPreviewPanel* m_newPanel {nullptr};
    wxStaticText* m_currentInfo {nullptr};
    wxStaticText* m_newInfo {nullptr};
    wxStaticText* m_newTitle {nullptr};

    wxStaticText* m_statusLabel {nullptr};
    wxButton* m_resetButton {nullptr};
    wxButton* m_saveButton {nullptr};

    std::unique_ptr<darauble::TrackReplacer> m_replacer;
    std::vector<darauble::GeoPoint> m_gpx;
    std::string m_filePath;
    std::string m_gpxFile;
    bool m_valid {false};
};
