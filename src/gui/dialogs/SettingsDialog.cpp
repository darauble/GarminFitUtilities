#include "SettingsDialog.hpp"
#include "../utils/SettingsManager.hpp"
#include "../../core/SettingsManager.hpp"
#include "../utils/FileDialogHelper.hpp"
#include <wx/filedlg.h>
#include <wx/statbox.h>

wxBEGIN_EVENT_TABLE(SettingsDialog, wxDialog)
    EVT_BUTTON(ID_BROWSE_OSM, SettingsDialog::OnBrowseOSM)
    EVT_BUTTON(ID_CLEAR_ZONES, SettingsDialog::OnClearZones)
    EVT_BUTTON(ID_RESET_FOLDER_MEMORY, SettingsDialog::OnResetFolderMemory)
    EVT_BUTTON(ID_CLEAR_API_KEY, SettingsDialog::OnClearApiKey)
    EVT_BUTTON(wxID_OK, SettingsDialog::OnOK)
wxEND_EVENT_TABLE()

SettingsDialog::SettingsDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, FromDIP(wxSize(520, 720)),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_osmFileCtrl(nullptr),
      m_weekStartDayChoice(nullptr),
      m_hrZone1Ctrl(nullptr),
      m_hrZone2Ctrl(nullptr),
      m_hrZone3Ctrl(nullptr),
      m_hrZone4Ctrl(nullptr),
      m_clearZonesButton(nullptr),
      m_apiKeyCtrl(nullptr) {
    CreateLayout();
}

void SettingsDialog::CreateLayout() {
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
    
    // Map Settings section
    wxStaticBoxSizer* mapSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Map Settings");
    
    // OSM File setting
    wxBoxSizer* osmSizer = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText* osmLabel = new wxStaticText(this, wxID_ANY, "OSM PBF File:");
    m_osmFileCtrl = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(300, -1)));
    wxButton* browseButton = new wxButton(this, ID_BROWSE_OSM, "Browse...");
    
    osmSizer->Add(osmLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    osmSizer->Add(m_osmFileCtrl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    osmSizer->Add(browseButton, 0, wxALIGN_CENTER_VERTICAL);
    
    wxStaticText* osmHelp = new wxStaticText(this, wxID_ANY, 
        "Select an OpenStreetMap PBF file for displaying maps with tracks.\nLeave empty to show tracks only.");
    osmHelp->SetFont(osmHelp->GetFont().Smaller());
    
    mapSizer->Add(osmSizer, 0, wxEXPAND | wxALL, 5);
    mapSizer->Add(osmHelp, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

    // Calendar Settings section
    wxStaticBoxSizer* calendarSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Calendar Settings");

    wxBoxSizer* weekStartSizer = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText* weekStartLabel = new wxStaticText(this, wxID_ANY, "Week starts on:");
    wxArrayString weekDays;
    weekDays.Add("Sunday");
    weekDays.Add("Monday");
    m_weekStartDayChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, weekDays);

    weekStartSizer->Add(weekStartLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 10);
    weekStartSizer->Add(m_weekStartDayChoice, 0, wxALIGN_CENTER_VERTICAL);

    calendarSizer->Add(weekStartSizer, 0, wxEXPAND | wxALL, 5);

    // HR Zones Settings section
    wxStaticBoxSizer* hrZonesSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Heart Rate Zones");

    wxStaticText* hrHelp = new wxStaticText(this, wxID_ANY,
        "Configure 5 HR zones using 4 thresholds (in BPM).\n"
        "Leave at 0 to disable zone coloring in graphs.");
    hrHelp->SetFont(hrHelp->GetFont().Smaller());
    hrZonesSizer->Add(hrHelp, 0, wxEXPAND | wxALL, 5);

    wxFlexGridSizer* zoneGrid = new wxFlexGridSizer(2, 5, 5);
    zoneGrid->AddGrowableCol(1);

    zoneGrid->Add(new wxStaticText(this, wxID_ANY, "Zone 1-2 threshold (BPM):"), 0, wxALIGN_CENTER_VERTICAL);
    m_hrZone1Ctrl = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 0, 220, 0);
    zoneGrid->Add(m_hrZone1Ctrl, 0, wxEXPAND);

    zoneGrid->Add(new wxStaticText(this, wxID_ANY, "Zone 2-3 threshold (BPM):"), 0, wxALIGN_CENTER_VERTICAL);
    m_hrZone2Ctrl = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 0, 220, 0);
    zoneGrid->Add(m_hrZone2Ctrl, 0, wxEXPAND);

    zoneGrid->Add(new wxStaticText(this, wxID_ANY, "Zone 3-4 threshold (BPM):"), 0, wxALIGN_CENTER_VERTICAL);
    m_hrZone3Ctrl = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 0, 220, 0);
    zoneGrid->Add(m_hrZone3Ctrl, 0, wxEXPAND);

    zoneGrid->Add(new wxStaticText(this, wxID_ANY, "Zone 4-5 threshold (BPM):"), 0, wxALIGN_CENTER_VERTICAL);
    m_hrZone4Ctrl = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                    FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 0, 220, 0);
    zoneGrid->Add(m_hrZone4Ctrl, 0, wxEXPAND);

    hrZonesSizer->Add(zoneGrid, 0, wxEXPAND | wxALL, 5);

    m_clearZonesButton = new wxButton(this, ID_CLEAR_ZONES, "Clear Zones");
    hrZonesSizer->Add(m_clearZonesButton, 0, wxALIGN_RIGHT | wxALL, 5);

    // File Dialogs Settings section
    wxStaticBoxSizer* fileDialogsSizer = new wxStaticBoxSizer(wxVERTICAL, this, "File Dialogs");

    wxStaticText* resetHelp = new wxStaticText(this, wxID_ANY,
        "Clear all remembered folder locations for file dialogs.\n"
        "File dialogs will revert to their default directories.");
    resetHelp->SetFont(resetHelp->GetFont().Smaller());
    fileDialogsSizer->Add(resetHelp, 0, wxEXPAND | wxALL, 5);

    wxButton* resetFolderMemoryButton = new wxButton(this, ID_RESET_FOLDER_MEMORY, "Reset Folder Memory");
    fileDialogsSizer->Add(resetFolderMemoryButton, 0, wxALIGN_RIGHT | wxALL, 5);

    // Garmin Connect Personal API section
    wxStaticBoxSizer* apiSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Garmin Connect");
    apiSizer->Add(new wxStaticText(this, wxID_ANY, "Personal API Key:"), 0, wxLEFT | wxRIGHT | wxTOP, 5);
    m_apiKeyCtrl = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                  wxTE_MULTILINE | wxTE_CHARWRAP | wxTE_NO_VSCROLL);
    m_apiKeyCtrl->SetFont(wxFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE)));
    // 5 wrapped lines of the monospace font (+ a little for borders/padding).
    const int lineH = m_apiKeyCtrl->GetCharHeight();
    m_apiKeyCtrl->SetMinSize(wxSize(-1, lineH * 5 + FromDIP(12)));
    apiSizer->Add(m_apiKeyCtrl, 0, wxEXPAND | wxALL, 5);

    wxBoxSizer* apiBottom = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText* apiHelp = new wxStaticText(this, wxID_ANY,
        "Create it in Garmin Connect Web: Account Settings > Personal API Key.\n"
        "Stored in the settings file (owner-only permissions). Whitespace is ignored.");
    apiHelp->SetFont(apiHelp->GetFont().Smaller());
    apiBottom->Add(apiHelp, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
    apiBottom->Add(new wxButton(this, ID_CLEAR_API_KEY, "Clear"), 0, wxALIGN_CENTER_VERTICAL);
    apiSizer->Add(apiBottom, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

    // Buttons
    wxStdDialogButtonSizer* buttonSizer = CreateStdDialogButtonSizer(wxOK | wxCANCEL);

    // Layout
    mainSizer->Add(mapSizer, 0, wxEXPAND | wxALL, 10);
    mainSizer->Add(calendarSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    mainSizer->Add(hrZonesSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    mainSizer->Add(fileDialogsSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    mainSizer->Add(apiSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    mainSizer->AddStretchSpacer();
    mainSizer->Add(buttonSizer, 0, wxEXPAND | wxALL, 10);
    
    SetSizer(mainSizer);

    // Load current settings
    SettingsManager& settings = SettingsManager::Instance();
    m_osmFileCtrl->SetValue(settings.GetString("map_osm_file", ""));
    m_weekStartDayChoice->SetSelection(settings.GetWeekStartDay());  // 0=Sunday, 1=Monday

    // Load HR zone thresholds
    m_hrZone1Ctrl->SetValue(settings.GetInt("hr_zone_threshold_1", 0));
    m_hrZone2Ctrl->SetValue(settings.GetInt("hr_zone_threshold_2", 0));
    m_hrZone3Ctrl->SetValue(settings.GetInt("hr_zone_threshold_3", 0));
    m_hrZone4Ctrl->SetValue(settings.GetInt("hr_zone_threshold_4", 0));

    m_apiKeyCtrl->SetValue(settings.GetPersonalApiKey());

    // Grow to fit the content if the default size is too small.
    SetMinSize(GetSizer()->GetMinSize() + (GetSize() - GetClientSize()));
    Fit();
}

void SettingsDialog::OnClearApiKey(wxCommandEvent& WXUNUSED(event)) {
    m_apiKeyCtrl->Clear();
}

void SettingsDialog::OnBrowseOSM(wxCommandEvent& event) {
    wxString osmPath = FileDialogHelper::GetOpenFile(
        this,
        "Select OSM PBF File",
        "OpenStreetMap PBF files (*.osm.pbf)|*.osm.pbf|All files (*.*)|*.*",
        FileDialogType::OSM_FILE,
        DefaultDirType::USER_HOME
    );

    if (!osmPath.IsEmpty()) {
        m_osmFileCtrl->SetValue(osmPath);
    }
}

void SettingsDialog::OnClearZones(wxCommandEvent& event) {
    m_hrZone1Ctrl->SetValue(0);
    m_hrZone2Ctrl->SetValue(0);
    m_hrZone3Ctrl->SetValue(0);
    m_hrZone4Ctrl->SetValue(0);
}

void SettingsDialog::OnResetFolderMemory(wxCommandEvent& event) {
    int result = wxMessageBox(
        "This will clear all remembered folder locations for file dialogs.\n"
        "File dialogs will revert to their default directories.\n\n"
        "Continue?",
        "Reset Folder Memory",
        wxYES_NO | wxICON_QUESTION,
        this
    );

    if (result != wxYES) {
        return;
    }

    SettingsManager& settings = SettingsManager::Instance();
    settings.DeleteKey("/last_directory/gpx_export");
    settings.DeleteKey("/last_directory/image_browse");
    settings.DeleteKey("/last_directory/image_save");
    settings.DeleteKey("/last_directory/fit_save");
    settings.DeleteKey("/last_directory/osm_file");

    wxMessageBox(
        "Folder memory has been reset.",
        "Reset Complete",
        wxOK | wxICON_INFORMATION,
        this
    );
}

void SettingsDialog::OnOK(wxCommandEvent& event) {
    // Save settings
    SettingsManager& settings = SettingsManager::Instance();
    settings.SetString("map_osm_file", m_osmFileCtrl->GetValue());
    settings.SetWeekStartDay(m_weekStartDayChoice->GetSelection());

    // Save HR zone thresholds
    settings.SetInt("hr_zone_threshold_1", m_hrZone1Ctrl->GetValue());
    settings.SetInt("hr_zone_threshold_2", m_hrZone2Ctrl->GetValue());
    settings.SetInt("hr_zone_threshold_3", m_hrZone3Ctrl->GetValue());
    settings.SetInt("hr_zone_threshold_4", m_hrZone4Ctrl->GetValue());

    // Only write when changed, so an unchanged dialog doesn't chmod the file.
    const std::string entered = darauble::core::SettingsManager::NormalizeApiKey(
            m_apiKeyCtrl->GetValue().ToStdString(wxConvUTF8));
    if (wxString::FromUTF8(entered) != settings.GetPersonalApiKey()) {
        settings.SetPersonalApiKey(m_apiKeyCtrl->GetValue());
    }

    // Notify parent about OSM file change (if it changed)
    // The parent can retrieve the new setting and update the map panel

    EndModal(wxID_OK);
}