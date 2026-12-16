#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/spinctrl.h>

class SettingsDialog : public wxDialog {
public:
    SettingsDialog(wxWindow* parent);
    virtual ~SettingsDialog() = default;

private:
    void CreateLayout();
    void OnBrowseOSM(wxCommandEvent& event);
    void OnClearZones(wxCommandEvent& event);
    void OnResetFolderMemory(wxCommandEvent& event);
    void OnOK(wxCommandEvent& event);
    void OnClearApiKey(wxCommandEvent& event);

    wxTextCtrl* m_osmFileCtrl;
    wxChoice* m_weekStartDayChoice;
    wxSpinCtrl* m_hrZone1Ctrl;
    wxSpinCtrl* m_hrZone2Ctrl;
    wxSpinCtrl* m_hrZone3Ctrl;
    wxSpinCtrl* m_hrZone4Ctrl;
    wxButton* m_clearZonesButton;
    wxTextCtrl* m_apiKeyCtrl;

    enum {
        ID_BROWSE_OSM = 5000,
        ID_CLEAR_ZONES = 5001,
        ID_RESET_FOLDER_MEMORY = 5002,
        ID_CLEAR_API_KEY = 5003
    };

    wxDECLARE_EVENT_TABLE();
};