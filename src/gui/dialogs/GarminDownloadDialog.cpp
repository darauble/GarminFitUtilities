#include "GarminDownloadDialog.hpp"

#include "../utils/SettingsManager.hpp"
#include "HttpClient.hpp"
#include "PersonalApiClient.hpp"

#include <wx/datetime.h>
#include <wx/dirdlg.h>
#include <wx/progdlg.h>
#include <wx/scrolwin.h>
#include <wx/statline.h>

#include <ctime>
#include <filesystem>
#include <set>
#include <system_error>

using namespace darauble::connect;
namespace fs = std::filesystem;

namespace {

wxString U(const std::string& s) { return wxString::FromUTF8(s); }
std::string S(const wxString& s) { return s.ToStdString(wxConvUTF8); }

} // namespace

// --------------------------------------------------------------- options -----

GarminDownloadDialog::GarminDownloadDialog(wxWindow* parent, const wxString& treeFolder)
    : wxDialog(parent, wxID_ANY, "Download from Garmin Connect", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_treeFolder(treeFolder) {
    SettingsManager& settings = SettingsManager::Instance();
    const bool remember = settings.GetDownloadRememberFolder();
    wxString folder = treeFolder;
    if (remember) {
        const wxString saved = settings.GetDownloadFolder();
        if (!saved.IsEmpty() && wxDirExists(saved)) folder = saved;
    }

    wxBoxSizer* main = new wxBoxSizer(wxVERTICAL);

    wxFlexGridSizer* grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(8));
    grid->AddGrowableCol(1);

    grid->Add(new wxStaticText(this, wxID_ANY, "Folder:"), 0, wxALIGN_CENTER_VERTICAL);
    wxBoxSizer* folderRow = new wxBoxSizer(wxHORIZONTAL);
    m_folderCtrl = new wxTextCtrl(this, wxID_ANY, folder, wxDefaultPosition, FromDIP(wxSize(380, -1)));
    wxButton* browse = new wxButton(this, wxID_ANY, "Browse...");
    folderRow->Add(m_folderCtrl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    folderRow->Add(browse, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(folderRow, 1, wxEXPAND);

    grid->AddSpacer(0);
    m_rememberCheck = new wxCheckBox(this, wxID_ANY, "Remember this folder");
    m_rememberCheck->SetValue(remember);
    grid->Add(m_rememberCheck, 0, wxALIGN_CENTER_VERTICAL);

    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);

    grid->Add(new wxStaticText(this, wxID_ANY, "Month:"), 0, wxALIGN_CENTER_VERTICAL);
    wxBoxSizer* monthRow = new wxBoxSizer(wxHORIZONTAL);
    wxArrayString months;
    for (int m = 0; m < 12; ++m) {
        months.Add(wxDateTime::GetMonthName(static_cast<wxDateTime::Month>(m)));
    }
    m_monthChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, months);
    m_monthChoice->SetSelection(tm.tm_mon);
    // Default size: on GTK the spin control's -/+ buttons need their natural width.
    m_yearCtrl = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                wxSP_ARROW_KEYS, 1990, 2200, tm.tm_year + 1900);
    monthRow->Add(m_monthChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    monthRow->Add(m_yearCtrl, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(monthRow, 0);

    main->Add(grid, 0, wxEXPAND | wxALL, FromDIP(10));

    wxArrayString modes;
    modes.Add("Only newer than the newest FIT file in the folder");
    modes.Add("Full month (existing files are never overwritten)");
    m_modeBox = new wxRadioBox(this, wxID_ANY, "Download", wxDefaultPosition, wxDefaultSize, modes, 1,
                               wxRA_SPECIFY_COLS);
    main->Add(m_modeBox, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(10));

    wxStaticText* help = new wxStaticText(this, wxID_ANY,
        "Files are saved into the folder itself (not its subfolders), named by their\n"
        "creation time (YYYY-MM-DD-HH-MM-SS.fit), with the Garmin Connect activity\n"
        "name in the .meta file. Same time but different content: you will be asked.");
    help->SetFont(help->GetFont().Smaller());
    main->Add(help, 0, wxEXPAND | wxALL, FromDIP(10));

    wxStdDialogButtonSizer* buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    if (wxWindow* ok = FindWindow(wxID_OK)) static_cast<wxButton*>(ok)->SetLabel("Download");
    main->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(10));

    SetSizerAndFit(main);
    CentreOnParent();

    browse->Bind(wxEVT_BUTTON, &GarminDownloadDialog::OnBrowse, this);
    m_rememberCheck->Bind(wxEVT_CHECKBOX, &GarminDownloadDialog::OnRememberToggled, this);
    Bind(wxEVT_BUTTON, &GarminDownloadDialog::OnOK, this, wxID_OK);
}

void GarminDownloadDialog::OnBrowse(wxCommandEvent& WXUNUSED(event)) {
    wxDirDialog dlg(this, "Download into folder", m_folderCtrl->GetValue(),
                    wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        m_folderCtrl->SetValue(dlg.GetPath());
        if (m_rememberCheck->GetValue()) SettingsManager::Instance().SetDownloadFolder(dlg.GetPath());
    }
}

void GarminDownloadDialog::OnOK(wxCommandEvent& WXUNUSED(event)) {
    if (!wxDirExists(m_folderCtrl->GetValue())) {
        wxMessageBox("The folder does not exist.", "Download", wxOK | wxICON_WARNING, this);
        return;
    }
    SettingsManager& settings = SettingsManager::Instance();
    const bool remember = m_rememberCheck->GetValue();
    settings.SetDownloadRememberFolder(remember);
    if (remember) settings.SetDownloadFolder(m_folderCtrl->GetValue());
    EndModal(wxID_OK);
}

void GarminDownloadDialog::OnRememberToggled(wxCommandEvent& WXUNUSED(event)) {
    // Persisted immediately (not only on Download), so closing the dialog keeps it.
    SettingsManager& settings = SettingsManager::Instance();
    const bool remember = m_rememberCheck->GetValue();
    settings.SetDownloadRememberFolder(remember);
    if (remember) {
        settings.SetDownloadFolder(m_folderCtrl->GetValue());
    } else {
        // Not remembered: the target follows the folder selected in the tree.
        m_folderCtrl->SetValue(m_treeFolder);
    }
}

DownloadRequest GarminDownloadDialog::GetRequest() const {
    DownloadRequest r;
    r.targetDir = S(m_folderCtrl->GetValue());
    r.year = m_yearCtrl->GetValue();
    r.month = m_monthChoice->GetSelection() + 1;
    r.mode = m_modeBox->GetSelection() == 0 ? DownloadMode::OnlyNewer : DownloadMode::FullMonth;
    return r;
}

// ------------------------------------------------------------- conflicts -----

GarminConflictDialog::GarminConflictDialog(wxWindow* parent, const std::vector<DownloadItem*>& conflicts,
                                           const wxString& targetDir)
    : wxDialog(parent, wxID_ANY, "Download conflicts", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_conflicts(conflicts) {
    wxBoxSizer* main = new wxBoxSizer(wxVERTICAL);
    main->Add(new wxStaticText(this, wxID_ANY,
        "These downloaded activities have the same creation time as a local file,\n"
        "but different content. Choose what to do with each:"), 0, wxALL, FromDIP(10));

    wxScrolledWindow* scroll = new wxScrolledWindow(this, wxID_ANY);
    scroll->SetScrollRate(0, FromDIP(10));
    wxFlexGridSizer* grid = new wxFlexGridSizer(2, FromDIP(6), FromDIP(12));
    grid->AddGrowableCol(0);

    std::set<std::string> reserved;
    for (DownloadItem* c : m_conflicts) {
        const std::string local = c->conflicting.front();
        std::error_code ec;
        auto localSize = fs::file_size(local, ec);
        std::string dup = NextFreeName(S(targetDir), c->created, reserved);
        reserved.insert(dup);

        wxString label = U(c->remote.startTimeLocal + "  " + c->remote.name) + "\n" +
                         wxString::Format("local %s (%llu bytes) / downloaded (%llu bytes)",
                                          U(fs::path(local).filename().string()),
                                          (unsigned long long)localSize, (unsigned long long)c->size);
        grid->Add(new wxStaticText(scroll, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);

        wxArrayString opts;
        opts.Add("Keep existing");
        opts.Add("Replace with downloaded");
        opts.Add("Keep both: " + U(dup));
        wxChoice* ch = new wxChoice(scroll, wxID_ANY, wxDefaultPosition, wxDefaultSize, opts);
        ch->SetSelection(0);
        grid->Add(ch, 0, wxALIGN_CENTER_VERTICAL);
        m_choices.push_back(ch);
    }
    scroll->SetSizer(grid);
    grid->FitInside(scroll);
    wxSize gridSize = grid->GetMinSize();
    scroll->SetMinSize(wxSize(gridSize.x + FromDIP(20), std::min(gridSize.y + FromDIP(10), FromDIP(400))));
    main->Add(scroll, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(10));

    wxStdDialogButtonSizer* buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL);
    main->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(main);
    CentreOnParent();
}

void GarminConflictDialog::ApplyChoices() {
    for (size_t i = 0; i < m_conflicts.size(); ++i) {
        switch (m_choices[i]->GetSelection()) {
            case 1: m_conflicts[i]->choice = ConflictChoice::ReplaceExisting; break;
            case 2: m_conflicts[i]->choice = ConflictChoice::AddDuplicate; break;
            default: m_conflicts[i]->choice = ConflictChoice::KeepExisting; break;
        }
    }
}

// ------------------------------------------------------------------ flow ------

bool RunGarminDownload(wxWindow* parent, const wxString& defaultFolder) {
    const std::string key = S(SettingsManager::Instance().GetPersonalApiKey());
    if (key.empty()) {
        wxMessageBox("No Personal API key set.\n\n"
                     "Create one in Garmin Connect Web (Account Settings > Personal API Key)\n"
                     "and enter it in Tools > Settings > Garmin Connect.",
                     "Download from Garmin Connect", wxOK | wxICON_INFORMATION, parent);
        return false;
    }

    GarminDownloadDialog opts(parent, defaultFolder);
    if (opts.ShowModal() != wxID_OK) return false;
    const DownloadRequest req = opts.GetRequest();

    CurlHttpClient http;
    PersonalApiClient api(http, key);
    DownloadSession session(api, req);

    std::string error;
    bool ok;
    {
        wxProgressDialog progress("Download from Garmin Connect", "Connecting...", 100, parent,
                                  wxPD_APP_MODAL | wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_ELAPSED_TIME);
        ok = session.Prepare([&](const std::string& msg, int done, int total) {
            if (total <= 0) return progress.Pulse(U(msg));
            return progress.Update(done * 100 / total, U(msg));
        }, error);
    }
    if (!ok) {
        wxMessageBox(U(error), "Download from Garmin Connect", wxOK | wxICON_ERROR, parent);
        return false;
    }

    auto conflicts = session.Conflicts();
    if (!conflicts.empty()) {
        GarminConflictDialog dlg(parent, conflicts, U(req.targetDir));
        if (dlg.ShowModal() == wxID_OK) dlg.ApplyChoices();  // Cancel keeps all existing
    }

    {
        wxProgressDialog progress("Download from Garmin Connect", "Saving...", 100, parent,
                                  wxPD_APP_MODAL | wxPD_AUTO_HIDE);
        session.Commit([&](const std::string& msg, int done, int total) {
            progress.Update(total > 0 ? done * 100 / total : 0, U(msg));
            return true;
        });
    }

    bool changed = false;
    bool problems = false;
    for (const auto& it : session.Items()) {
        if (it.installed) changed = true;
        if (it.state == ItemState::Error || (!it.installed && it.state == ItemState::New)) problems = true;
    }

    // Report.
    wxDialog report(parent, wxID_ANY, "Download report", wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    wxBoxSizer* s = new wxBoxSizer(wxVERTICAL);
    wxTextCtrl* text = new wxTextCtrl(&report, wxID_ANY, U(session.Summary()), wxDefaultPosition,
                                      parent->FromDIP(wxSize(640, 360)),
                                      wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    if (problems) {
        wxStaticText* warn = new wxStaticText(&report, wxID_ANY, "Some activities could not be downloaded or saved:");
        warn->SetForegroundColour(*wxRED);
        s->Add(warn, 0, wxLEFT | wxRIGHT | wxTOP, report.FromDIP(10));
    }
    s->Add(text, 1, wxEXPAND | wxALL, report.FromDIP(10));
    s->Add(report.CreateStdDialogButtonSizer(wxOK), 0, wxEXPAND | wxALL, report.FromDIP(10));
    report.SetSizerAndFit(s);
    report.CentreOnParent();
    report.ShowModal();

    return changed;
}
