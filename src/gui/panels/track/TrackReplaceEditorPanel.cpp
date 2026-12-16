#include "TrackReplaceEditorPanel.hpp"
#include "FitArchive.hpp"

#include "../../utils/FileDialogHelper.hpp"

#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/statline.h>

#include <cmath>
#include <filesystem>

using darauble::GeoPoint;
using darauble::TrackReplacer;
using darauble::TrackReplaceOptions;
using darauble::TrackReplaceStats;
namespace geo = darauble::geo;

namespace {

enum {
    ID_CHOOSE_GPX = 3200,
    ID_CLEAR_GPX,
    ID_ADVANCED,
    ID_SESSION_ONLY,
    ID_MOVE,
    ID_MOVE_ENTRY,
    ID_USE_START,
    ID_RESET,
    ID_SAVE
};

const wxColour INVALID_COLOR(255, 205, 205);
const wxColour ERROR_COLOR(190, 30, 30);
const wxColour NOTE_COLOR(110, 110, 110);

wxString kilometers(double meters) {
    return std::isnan(meters) ? wxString("-") : wxString::Format("%.2f km", meters / 1000.0);
}

wxString latLon(const GeoPoint& p) {
    return wxString::FromUTF8(geo::formatLatLon(p, 6));
}

}

TrackReplaceEditorPanel::TrackReplaceEditorPanel(wxWindow* parent) :
    wxPanel(parent, wxID_ANY)
{
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // ---- GPX file ----
    wxBoxSizer* gpxRow = new wxBoxSizer(wxHORIZONTAL);
    gpxRow->Add(new wxStaticText(this, wxID_ANY, "GPX file:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    m_gpxPath = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
    m_gpxPath->SetHint("None: the activity's own track (only moving is possible)");
    gpxRow->Add(m_gpxPath, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    m_chooseGpxButton = new wxButton(this, ID_CHOOSE_GPX, "Choose GPX...");
    gpxRow->Add(m_chooseGpxButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    m_clearGpxButton = new wxButton(this, ID_CLEAR_GPX, "Remove", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    gpxRow->Add(m_clearGpxButton, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(gpxRow, 0, wxEXPAND | wxBOTTOM, FromDIP(8));

    // ---- Options ----
    wxBoxSizer* optionsRow = new wxBoxSizer(wxHORIZONTAL);
    m_advanced = new wxCheckBox(this, ID_ADVANCED, "Advanced: interpolate a point for every record");
    m_advanced->SetToolTip("--advanced: every record gets its own point on the GPX track at its distance.\n"
                           "Off: each record gets the next GPX point at or after its distance.");
    optionsRow->Add(m_advanced, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(24));
    m_sessionOnly = new wxCheckBox(this, ID_SESSION_ONLY, "Session only: change only the start and end points");
    m_sessionOnly->SetToolTip("--session: the records are left as they are, only the session's start and end\n"
                              "positions are set (to the ends of the GPX track or of the moved track).");
    optionsRow->Add(m_sessionOnly, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(optionsRow, 0, wxEXPAND | wxBOTTOM, FromDIP(6));

    wxBoxSizer* moveRow = new wxBoxSizer(wxHORIZONTAL);
    m_move = new wxCheckBox(this, ID_MOVE, "Move the start to:");
    m_move->SetToolTip("--move: rotate the track over the globe so that it starts at this point.\n"
                       "The shape, the size and the orientation to the north are kept.");
    moveRow->Add(m_move, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
    m_moveEntry = new wxTextCtrl(this, ID_MOVE_ENTRY, "", wxDefaultPosition, FromDIP(wxSize(240, -1)));
    m_moveEntry->SetHint("latitude, longitude");
    m_moveEntry->SetToolTip("Decimal degrees, e.g. 54.6872, 25.2797 or 33.9249S 18.4241E\n"
                            "(the format a map application copies)");
    moveRow->Add(m_moveEntry, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    m_useStartButton = new wxButton(this, ID_USE_START, "Current start", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    m_useStartButton->SetToolTip("Put the current start of the track into the entry");
    moveRow->Add(m_useStartButton, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(moveRow, 0, wxEXPAND | wxBOTTOM, FromDIP(10));

    // ---- Previews side by side ----
    wxBoxSizer* previews = new wxBoxSizer(wxHORIZONTAL);

    wxBoxSizer* currentBox = new wxBoxSizer(wxVERTICAL);
    currentBox->Add(new wxStaticText(this, wxID_ANY, "Current track"), 0, wxBOTTOM, FromDIP(3));
    m_currentPanel = new TrackPreviewPanel(this);
    currentBox->Add(m_currentPanel, 1, wxEXPAND | wxBOTTOM, FromDIP(3));
    m_currentInfo = new wxStaticText(this, wxID_ANY, "");
    m_currentInfo->SetForegroundColour(NOTE_COLOR);
    currentBox->Add(m_currentInfo, 0);
    previews->Add(currentBox, 1, wxEXPAND | wxRIGHT, FromDIP(12));

    wxBoxSizer* newBox = new wxBoxSizer(wxVERTICAL);
    m_newTitle = new wxStaticText(this, wxID_ANY, "New track");
    newBox->Add(m_newTitle, 0, wxBOTTOM, FromDIP(3));
    m_newPanel = new TrackPreviewPanel(this);
    newBox->Add(m_newPanel, 1, wxEXPAND | wxBOTTOM, FromDIP(3));
    m_newInfo = new wxStaticText(this, wxID_ANY, "");
    m_newInfo->SetForegroundColour(NOTE_COLOR);
    newBox->Add(m_newInfo, 0);
    previews->Add(newBox, 1, wxEXPAND);

    root->Add(previews, 1, wxEXPAND | wxBOTTOM, FromDIP(10));

    root->Add(new wxStaticLine(this), 0, wxEXPAND | wxBOTTOM, FromDIP(8));

    m_statusLabel = new wxStaticText(this, wxID_ANY, "");
    root->Add(m_statusLabel, 0, wxEXPAND | wxBOTTOM, FromDIP(8));

    // ---- Buttons ----
    wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    m_resetButton = new wxButton(this, ID_RESET, "Reset");
    m_saveButton = new wxButton(this, ID_SAVE, "Save As...");
    buttons->Add(m_resetButton, 0, wxRIGHT, FromDIP(8));
    buttons->Add(m_saveButton, 0);
    root->Add(buttons, 0, wxEXPAND);

    SetSizer(root);

    Bind(wxEVT_BUTTON, &TrackReplaceEditorPanel::OnChooseGpx, this, ID_CHOOSE_GPX);
    Bind(wxEVT_BUTTON, &TrackReplaceEditorPanel::OnClearGpx, this, ID_CLEAR_GPX);
    Bind(wxEVT_CHECKBOX, &TrackReplaceEditorPanel::OnOptionChanged, this, ID_ADVANCED);
    Bind(wxEVT_CHECKBOX, &TrackReplaceEditorPanel::OnOptionChanged, this, ID_SESSION_ONLY);
    Bind(wxEVT_CHECKBOX, &TrackReplaceEditorPanel::OnMoveToggled, this, ID_MOVE);
    Bind(wxEVT_TEXT, &TrackReplaceEditorPanel::OnMoveText, this, ID_MOVE_ENTRY);
    Bind(wxEVT_BUTTON, &TrackReplaceEditorPanel::OnUseStart, this, ID_USE_START);
    Bind(wxEVT_BUTTON, &TrackReplaceEditorPanel::OnReset, this, ID_RESET);
    Bind(wxEVT_BUTTON, &TrackReplaceEditorPanel::OnSave, this, ID_SAVE);

    Clear();
}

void TrackReplaceEditorPanel::ResetOptions() {
    m_gpx.clear();
    m_gpxFile.clear();
    m_gpxPath->ChangeValue("");
    m_advanced->SetValue(true);      // always on by default
    m_sessionOnly->SetValue(false);
    m_move->SetValue(false);
    m_moveEntry->ChangeValue("");
    m_moveEntry->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
}

void TrackReplaceEditorPanel::Clear() {
    m_replacer.reset();
    m_filePath.clear();
    m_valid = false;

    ResetOptions();

    m_currentPanel->SetTracks({});
    m_currentPanel->SetMessage("No activity");
    m_newPanel->SetTracks({});
    m_newPanel->SetMessage("");
    m_currentInfo->SetLabel("");
    m_newInfo->SetLabel("");
    SetStatus("No workout selected", false);

    UpdateControls();
    Layout();
}

void TrackReplaceEditorPanel::SetFile(const std::string& filePath) {
    Clear();
    m_filePath = filePath;

    try {
        m_replacer = std::make_unique<TrackReplacer>(filePath);
    } catch (const std::exception& e) {
        m_replacer.reset();
        SetStatus(wxString("This activity cannot be edited: ") + e.what(), true);
        Layout();
        return;
    }

    const auto& track = m_replacer->track();

    m_currentPanel->SetMessage(m_replacer->recordCount() == 0 ? "The records have no position fields" : "No GPS positions in this activity");
    m_currentPanel->SetTracks(track);

    if (!track.empty()) {
        m_currentInfo->SetLabel(wxString::Format("%zu points, %s\nStart: %s",
            track.size(), kilometers(TrackReplacer::trackLength(track)), latLon(track.front())));
    } else {
        m_currentInfo->SetLabel(wxString::Format("%zu records with position fields", m_replacer->recordCount()));
    }

    UpdateControls();
    Recalculate();
}

GeoPoint TrackReplaceEditorPanel::SourceStart() const {
    if (!m_gpx.empty()) return m_gpx.front();
    if (!m_replacer) return {};
    if (m_sessionOnly->GetValue()) return m_replacer->start();
    return m_replacer->track().empty() ? GeoPoint {} : m_replacer->track().front();
}

void TrackReplaceEditorPanel::UpdateControls() {
    bool loaded = m_replacer != nullptr;

    m_chooseGpxButton->Enable(loaded);
    m_clearGpxButton->Enable(loaded && !m_gpx.empty());
    m_sessionOnly->Enable(loaded);
    m_advanced->Enable(loaded && !m_sessionOnly->GetValue() && !m_gpx.empty());
    m_move->Enable(loaded);
    m_moveEntry->Enable(loaded && m_move->GetValue());
    m_useStartButton->Enable(loaded && m_move->GetValue() && SourceStart().valid());
    m_resetButton->Enable(loaded);
    m_saveButton->Enable(loaded && m_valid);
}

void TrackReplaceEditorPanel::SetStatus(const wxString& text, bool error) {
    m_statusLabel->SetLabel(text);
    m_statusLabel->SetForegroundColour(error ? ERROR_COLOR : NOTE_COLOR);
    m_statusLabel->Wrap(std::max(FromDIP(300), GetClientSize().GetWidth() - FromDIP(20)));
}

bool TrackReplaceEditorPanel::ReadOptions(TrackReplaceOptions& options, wxString& error) {
    options.sessionOnly = m_sessionOnly->GetValue();
    options.advanced = m_advanced->GetValue() && !options.sessionOnly;

    bool invalid = false;

    if (m_move->GetValue()) {
        GeoPoint point;

        if (geo::parseLatLon(m_moveEntry->GetValue().ToStdString(wxConvUTF8), point)) {
            options.moveTo = point;
        } else {
            invalid = true;
            error = "The point to move to must be \"latitude, longitude\" in decimal degrees, e.g. 54.6872, 25.2797";
        }
    }

    m_moveEntry->SetBackgroundColour(invalid ? INVALID_COLOR : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
    m_moveEntry->Refresh();

    return !invalid;
}

void TrackReplaceEditorPanel::Recalculate() {
    m_valid = false;

    if (!m_replacer) {
        UpdateControls();
        return;
    }

    TrackReplaceOptions options;
    wxString error;

    m_newTitle->SetLabel(m_gpx.empty() ? "New track (moved)" : "New track (from the GPX file)");

    if (!ReadOptions(options, error)) {
        m_newPanel->SetTracks({});
        m_newPanel->SetMessage("");
        m_newInfo->SetLabel("");
        SetStatus(error, true);
        UpdateControls();
        Layout();
        return;
    }

    if (m_gpx.empty() && !options.moveTo) {
        m_newPanel->SetTracks({});
        m_newPanel->SetMessage("Choose a GPX file or move the track");
        m_newInfo->SetLabel("");
        SetStatus("", false);
        UpdateControls();
        Layout();
        return;
    }

    try {
        TrackReplaceStats stats = m_replacer->run(m_gpx.empty() ? nullptr : &m_gpx, options);

        if (options.sessionOnly) {
            // The records stay; show where the session start and end go.
            m_newPanel->SetTracks(m_gpx.empty() ? std::vector<GeoPoint> {} : m_replacer->sourceTrack(),
                                  m_gpx.empty() ? m_replacer->sourceTrack() : std::vector<GeoPoint> {});
            m_newInfo->SetLabel(wxString::Format("Session start: %s\nSession end: %s",
                latLon(stats.start), latLon(stats.end)));
        } else {
            // The part of the GPX track the records use, over the whole GPX track.
            m_newPanel->SetTracks(m_replacer->resultTrack(),
                                  m_gpx.empty() ? std::vector<GeoPoint> {} : m_replacer->sourceTrack());

            wxString info = wxString::Format("%zu records", stats.records);
            if (!m_gpx.empty()) {
                info += wxString::Format(" from %zu GPX points (%s)", stats.sourcePoints, kilometers(stats.sourceDistance));
            }
            info += "\nStart: " + latLon(m_replacer->resultTrack().empty() ? GeoPoint {} : m_replacer->resultTrack().front());
            m_newInfo->SetLabel(info);
        }

        wxString status;
        for (const auto& note : stats.notes) {
            status += (status.IsEmpty() ? "" : "\n") + wxString::FromUTF8(note) + ".";
        }

        if (status.IsEmpty()) {
            status = wxString::Format("%zu records, %zu session(s) and %zu lap(s) will be updated.",
                                      stats.records, stats.sessions, stats.laps);
        }

        SetStatus(status, false);
        m_valid = true;
    } catch (const std::exception& e) {
        m_newPanel->SetTracks({});
        m_newPanel->SetMessage("");
        m_newInfo->SetLabel("");
        SetStatus(wxString::FromUTF8(e.what()), true);
    }

    UpdateControls();
    Layout();
}

void TrackReplaceEditorPanel::OnChooseGpx(wxCommandEvent&) {
    if (!m_replacer) return;

    wxString path = FileDialogHelper::GetOpenFile(
        this,
        "Choose the GPX track",
        "GPX files (*.gpx)|*.gpx;*.GPX|All files (*.*)|*.*",
        FileDialogType::GPX_IMPORT,
        DefaultDirType::FIT_FILE_DIR,
        m_filePath
    );

    if (path.IsEmpty()) return;

    try {
        m_gpx = TrackReplacer::readGpx(path.ToStdString(wxConvUTF8));
        m_gpxFile = path.ToStdString(wxConvUTF8);
        m_gpxPath->ChangeValue(path);
        m_gpxPath->SetInsertionPointEnd();

        // A point typed for the activity's own track does not fit the GPX one.
        if (m_move->GetValue()) m_moveEntry->ChangeValue(latLon(m_gpx.front()));
    } catch (const std::exception& e) {
        wxMessageBox(wxString("Cannot use this GPX file: ") + wxString::FromUTF8(e.what()),
                     "Replace Track", wxOK | wxICON_ERROR, this);
        return;
    }

    Recalculate();
}

void TrackReplaceEditorPanel::OnClearGpx(wxCommandEvent&) {
    m_gpx.clear();
    m_gpxFile.clear();
    m_gpxPath->ChangeValue("");
    Recalculate();
}

void TrackReplaceEditorPanel::OnOptionChanged(wxCommandEvent&) {
    Recalculate();
}

void TrackReplaceEditorPanel::OnMoveToggled(wxCommandEvent&) {
    // Start from where the track is now, so that only the needed digits are edited.
    if (m_move->GetValue() && m_moveEntry->GetValue().Trim().IsEmpty() && SourceStart().valid()) {
        m_moveEntry->ChangeValue(latLon(SourceStart()));
    }

    Recalculate();

    if (m_move->GetValue()) {
        m_moveEntry->SetFocus();
        m_moveEntry->SelectAll();
    }
}

void TrackReplaceEditorPanel::OnMoveText(wxCommandEvent&) {
    Recalculate();
}

void TrackReplaceEditorPanel::OnUseStart(wxCommandEvent&) {
    GeoPoint start = SourceStart();
    if (start.valid()) {
        m_moveEntry->ChangeValue(latLon(start));
        Recalculate();
    }
}

void TrackReplaceEditorPanel::OnReset(wxCommandEvent&) {
    ResetOptions();
    Recalculate();
}

void TrackReplaceEditorPanel::OnSave(wxCommandEvent&) {
    if (!m_replacer || !m_valid) return;

    TrackReplaceOptions options;
    wxString error;

    if (!ReadOptions(options, error)) {
        wxMessageBox(error, "Replace Track", wxOK | wxICON_ERROR, this);
        return;
    }

    // "x-moved.fit" / "x-gpx.fit" (".fit.7z" for a compressed activity)
    const std::string current = m_filePath;
    wxString defaultName = wxString::FromUTF8(darauble::core::FitStem(current) +
                                              (m_gpx.empty() ? "-moved" : "-gpx") +
                                              darauble::core::FitExtensionOf(current));

    wxString savePath = FileDialogHelper::GetSaveFile(
        this,
        "Save the activity with the new track as",
        defaultName,
        "FIT files (*.fit;*.fit.7z)|*.fit;*.fit.7z|All files (*.*)|*.*",
        FileDialogType::FIT_SAVE,
        DefaultDirType::FIT_FILE_DIR,
        m_filePath
    );

    if (savePath.IsEmpty()) return;

    std::string out = savePath.ToStdString(wxConvUTF8);
    std::error_code ec;

    if (std::filesystem::exists(out, ec) && std::filesystem::equivalent(out, m_filePath, ec)) {
        wxMessageBox("The edited activity cannot replace the original file. Choose another name.",
                     "Replace Track", wxOK | wxICON_WARNING, this);
        return;
    }

    try {
        TrackReplaceStats stats = m_replacer->run(m_gpx.empty() ? nullptr : &m_gpx, options, std::filesystem::path(out));

        wxMessageBox(wxString::Format("Saved %s\n%zu records, %zu session(s) and %zu lap(s) updated.",
                                      savePath, stats.records, stats.sessions, stats.laps),
                     "Replace Track", wxOK | wxICON_INFORMATION, this);
    } catch (const std::exception& e) {
        wxMessageBox(wxString("Cannot save: ") + wxString::FromUTF8(e.what()), "Replace Track", wxOK | wxICON_ERROR, this);
    }
}
