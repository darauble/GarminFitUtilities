#include "ShortenEditorPanel.hpp"
#include "FitArchive.hpp"

#include "../../utils/FileDialogHelper.hpp"

#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/statline.h>

#include <cmath>
#include <filesystem>

using darauble::ActivityShortener;
using darauble::ShortenRange;
using darauble::ShortenStats;

namespace {

enum {
    ID_START = 3100,
    ID_END,
    ID_RESET_START,
    ID_RESET_END,
    ID_RESET_ALL,
    ID_SAVE
};

const wxColour INVALID_COLOR(255, 205, 205);
const wxColour ERROR_COLOR(190, 30, 30);
const wxColour NOTE_COLOR(110, 110, 110);

wxString kilometers(double meters) {
    return std::isnan(meters) ? wxString("-") : wxString::Format("%.2f km", meters / 1000.0);
}

wxString speed(double mps) {
    return std::isnan(mps) ? wxString("-") : wxString::Format("%.1f km/h", mps * 3.6);
}

}

ShortenEditorPanel::ShortenEditorPanel(wxWindow* parent) :
    wxPanel(parent, wxID_ANY)
{
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // ---- Start and end entries ----
    wxBoxSizer* entries = new wxBoxSizer(wxHORIZONTAL);

    entries->Add(new wxStaticText(this, wxID_ANY, "Start:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    m_startEntry = new wxTextCtrl(this, ID_START, "0:00", wxDefaultPosition, FromDIP(wxSize(90, -1)), wxTE_PROCESS_ENTER);
    m_startEntry->SetToolTip("Time from the beginning of the activity: [H:]MM:SS");
    entries->Add(m_startEntry, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    m_resetStartButton = new wxButton(this, ID_RESET_START, "Reset", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    entries->Add(m_resetStartButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 24);

    entries->Add(new wxStaticText(this, wxID_ANY, "End:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    m_endEntry = new wxTextCtrl(this, ID_END, "", wxDefaultPosition, FromDIP(wxSize(90, -1)), wxTE_PROCESS_ENTER);
    m_endEntry->SetToolTip("Time from the beginning of the activity: [H:]MM:SS");
    entries->Add(m_endEntry, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    m_resetEndButton = new wxButton(this, ID_RESET_END, "Full length", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    entries->Add(m_resetEndButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 24);

    m_cutLabel = new wxStaticText(this, wxID_ANY, "");
    entries->Add(m_cutLabel, 1, wxALIGN_CENTER_VERTICAL);

    root->Add(entries, 0, wxEXPAND | wxBOTTOM, 10);

    // ---- Graphs side by side ----
    wxBoxSizer* graphs = new wxBoxSizer(wxHORIZONTAL);

    wxBoxSizer* speedBox = new wxBoxSizer(wxVERTICAL);
    speedBox->Add(new wxStaticText(this, wxID_ANY, "Speed (drag the markers to set the new start and end)"), 0, wxBOTTOM, 3);
    m_speedPanel = new ShortenSpeedPanel(this);
    speedBox->Add(m_speedPanel, 1, wxEXPAND);
    graphs->Add(speedBox, 3, wxEXPAND | wxRIGHT, 12);

    wxBoxSizer* trackBox = new wxBoxSizer(wxVERTICAL);
    trackBox->Add(new wxStaticText(this, wxID_ANY, "Track after the change"), 0, wxBOTTOM, 3);
    m_trackPanel = new ShortenTrackPanel(this);
    trackBox->Add(m_trackPanel, 1, wxEXPAND);
    graphs->Add(trackBox, 2, wxEXPAND);

    root->Add(graphs, 1, wxEXPAND | wxBOTTOM, 10);

    root->Add(new wxStaticLine(this), 0, wxEXPAND | wxBOTTOM, 8);

    // ---- Before / after ----
    static const char* rowNames[5] = {"Length", "Distance", "Laps", "Records", "Max speed"};

    wxFlexGridSizer* grid = new wxFlexGridSizer(3, FromDIP(4), FromDIP(24));
    grid->AddGrowableCol(0, 0);

    wxFont bold = GetFont().Bold();
    wxStaticText* blank = new wxStaticText(this, wxID_ANY, "");
    wxStaticText* beforeTitle = new wxStaticText(this, wxID_ANY, "Before");
    wxStaticText* afterTitle = new wxStaticText(this, wxID_ANY, "After");
    beforeTitle->SetFont(bold);
    afterTitle->SetFont(bold);
    grid->Add(blank);
    grid->Add(beforeTitle);
    grid->Add(afterTitle);

    for (int i = 0; i < 5; i++) {
        grid->Add(new wxStaticText(this, wxID_ANY, rowNames[i]), 0, wxRIGHT, 12);
        m_before[i] = new wxStaticText(this, wxID_ANY, "-");
        m_after[i] = new wxStaticText(this, wxID_ANY, "-");
        m_after[i]->SetFont(bold);
        grid->Add(m_before[i], 0);
        grid->Add(m_after[i], 0);
    }

    root->Add(grid, 0, wxBOTTOM, 8);

    m_lapsLabel = new wxStaticText(this, wxID_ANY, "");
    root->Add(m_lapsLabel, 0, wxBOTTOM, 4);

    m_messageLabel = new wxStaticText(this, wxID_ANY, "");
    m_messageLabel->SetForegroundColour(ERROR_COLOR);
    root->Add(m_messageLabel, 0, wxBOTTOM, 4);

    m_noteLabel = new wxStaticText(this, wxID_ANY, "");
    m_noteLabel->SetForegroundColour(NOTE_COLOR);
    root->Add(m_noteLabel, 0, wxBOTTOM, 8);

    // ---- Buttons ----
    wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    m_resetButton = new wxButton(this, ID_RESET_ALL, "Reset");
    m_saveButton = new wxButton(this, ID_SAVE, "Save As...");
    buttons->Add(m_resetButton, 0, wxRIGHT, 8);
    buttons->Add(m_saveButton, 0);
    root->Add(buttons, 0, wxEXPAND);

    SetSizer(root);

    Bind(wxEVT_TEXT, &ShortenEditorPanel::OnTextChanged, this, ID_START);
    Bind(wxEVT_TEXT, &ShortenEditorPanel::OnTextChanged, this, ID_END);
    Bind(wxEVT_TEXT_ENTER, &ShortenEditorPanel::OnTextChanged, this, ID_START);
    Bind(wxEVT_TEXT_ENTER, &ShortenEditorPanel::OnTextChanged, this, ID_END);
    m_startEntry->Bind(wxEVT_KILL_FOCUS, &ShortenEditorPanel::OnTextLostFocus, this);
    m_endEntry->Bind(wxEVT_KILL_FOCUS, &ShortenEditorPanel::OnTextLostFocus, this);
    Bind(wxEVT_BUTTON, &ShortenEditorPanel::OnResetStart, this, ID_RESET_START);
    Bind(wxEVT_BUTTON, &ShortenEditorPanel::OnResetEnd, this, ID_RESET_END);
    Bind(wxEVT_BUTTON, &ShortenEditorPanel::OnResetAll, this, ID_RESET_ALL);
    Bind(wxEVT_BUTTON, &ShortenEditorPanel::OnSave, this, ID_SAVE);

    m_speedPanel->onRangeChanged = [this](double start, double end, bool final) { OnGraphRange(start, end, final); };

    Clear();
}

void ShortenEditorPanel::SetEntry(wxTextCtrl* entry, const wxString& text) {
    m_updating = true;
    entry->ChangeValue(text);
    m_updating = false;
}

void ShortenEditorPanel::MarkInvalid(wxTextCtrl* entry, bool invalid) {
    entry->SetBackgroundColour(invalid ? INVALID_COLOR : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW));
    entry->Refresh();
}

void ShortenEditorPanel::Clear() {
    m_shortener.reset();
    m_filePath.clear();
    m_fullLengthText.clear();
    m_valid = false;

    m_speedPanel->SetInfo(nullptr);
    m_trackPanel->SetInfo(nullptr);
    SetEntry(m_startEntry, "0:00");
    SetEntry(m_endEntry, "");
    MarkInvalid(m_startEntry, false);
    MarkInvalid(m_endEntry, false);

    for (int i = 0; i < 5; i++) {
        m_before[i]->SetLabel("-");
        m_after[i]->SetLabel("-");
    }

    m_cutLabel->SetLabel("");
    m_lapsLabel->SetLabel("");
    m_noteLabel->SetLabel("");
    m_messageLabel->SetLabel("No workout selected");

    for (wxWindow* w : {static_cast<wxWindow*>(m_startEntry), static_cast<wxWindow*>(m_endEntry),
                        static_cast<wxWindow*>(m_resetStartButton), static_cast<wxWindow*>(m_resetEndButton),
                        static_cast<wxWindow*>(m_resetButton), static_cast<wxWindow*>(m_saveButton),
                        static_cast<wxWindow*>(m_speedPanel)}) {
        w->Enable(false);
    }

    Layout();
}

void ShortenEditorPanel::SetFile(const std::string& filePath) {
    Clear();
    m_filePath = filePath;

    try {
        m_shortener = std::make_unique<ActivityShortener>(filePath);
    } catch (const std::exception& e) {
        m_shortener.reset();
        m_messageLabel->SetLabel(wxString("This activity cannot be shortened: ") + e.what());
        Layout();
        return;
    }

    const auto& info = m_shortener->info();

    m_fullLengthText = ActivityShortener::formatTime(info.duration, true);

    for (wxWindow* w : {static_cast<wxWindow*>(m_startEntry), static_cast<wxWindow*>(m_endEntry),
                        static_cast<wxWindow*>(m_resetStartButton), static_cast<wxWindow*>(m_resetEndButton),
                        static_cast<wxWindow*>(m_resetButton), static_cast<wxWindow*>(m_speedPanel)}) {
        w->Enable(true);
    }

    m_speedPanel->SetInfo(&info);
    m_trackPanel->SetInfo(&info);
    SetEntry(m_startEntry, "0:00");
    SetEntry(m_endEntry, m_fullLengthText);

    // The "Before" column does not change while the file is loaded.
    m_before[0]->SetLabel(m_fullLengthText);
    m_before[1]->SetLabel(info.samples.empty() || std::isnan(info.samples.back().distance) ? "-" : kilometers(info.samples.back().distance));

    double maxSpeed = 0;
    for (const auto& s : info.samples) {
        if (!std::isnan(s.speed)) maxSpeed = std::max(maxSpeed, s.speed);
    }

    m_before[2]->SetLabel(wxString::Format("%zu", info.laps.size()));
    m_before[3]->SetLabel(wxString::Format("%zu", info.samples.size()));
    m_before[4]->SetLabel(info.hasSpeed ? speed(maxSpeed) : "-");

    Recalculate();
}

bool ShortenEditorPanel::ReadRange(ShortenRange& range, wxString& error) {
    bool ok = true;
    double seconds;

    wxString startText = m_startEntry->GetValue().Trim().Trim(false);
    wxString endText = m_endEntry->GetValue().Trim().Trim(false);

    if (!startText.IsEmpty() && ActivityShortener::parseTime(startText.ToStdString(), seconds)) {
        MarkInvalid(m_startEntry, false);

        if (seconds > 0) range.start = seconds;
    } else {
        MarkInvalid(m_startEntry, true);
        error = "The start time must be [H:]MM:SS";
        ok = false;
    }

    // The unchanged "full length" text means "keep the end".
    if (endText == m_fullLengthText) {
        MarkInvalid(m_endEntry, false);
    } else if (!endText.IsEmpty() && ActivityShortener::parseTime(endText.ToStdString(), seconds)) {
        MarkInvalid(m_endEntry, false);
        range.end = seconds;
    } else {
        MarkInvalid(m_endEntry, true);
        error = ok ? "The end time must be [H:]MM:SS" : "The start and end times must be [H:]MM:SS";
        ok = false;
    }

    return ok;
}

void ShortenEditorPanel::Recalculate() {
    if (!m_shortener) return;

    const auto& info = m_shortener->info();
    ShortenRange range;
    wxString error;

    m_valid = false;
    m_saveButton->Enable(false);

    if (!ReadRange(range, error)) {
        ShowResult(nullptr, error, true);
        return;
    }

    double start = range.start.value_or(0.0);
    double end = range.end && *range.end < info.duration ? *range.end : info.duration;

    if (!range.start && !(range.end && *range.end < info.duration)) {
        // Nothing changed.
        m_speedPanel->SetRange(0, info.duration);
        m_trackPanel->SetRange(0, info.duration);
        ShowResult(nullptr, "", false);
        m_cutLabel->SetLabel("No change");
        return;
    }

    start = std::round(start);
    end = std::round(end);

    try {
        ShortenStats stats = m_shortener->run(range);
        m_speedPanel->SetRange(stats.startSec, stats.endSec);
        m_trackPanel->SetRange(stats.startSec, stats.endSec);
        ShowResult(&stats, "", false);
        m_valid = true;
        m_saveButton->Enable(true);
    } catch (const std::exception& e) {
        m_speedPanel->SetRange(std::min(start, info.duration), std::min(end, info.duration));
        m_trackPanel->SetRange(std::min(start, info.duration), std::min(end, info.duration));
        ShowResult(nullptr, e.what(), true);
    }
}

wxString ShortenEditorPanel::DescribeLaps(double start, double end) const {
    const auto& laps = m_shortener->info().laps;
    wxString shortened, removed;

    for (size_t i = 0; i < laps.size(); i++) {
        double ls = std::max(laps[i].start, start), le = std::min(laps[i].end, end);

        if (le - ls <= 0.5) {
            removed += (removed.IsEmpty() ? "" : ", ") + wxString::Format("%zu", i + 1);
        } else if (std::fabs(ls - laps[i].start) > 1e-6 || std::fabs(le - laps[i].end) > 1e-6) {
            shortened += (shortened.IsEmpty() ? "" : ", ") + wxString::Format("%zu", i + 1);
        }
    }

    wxString text;

    if (!shortened.IsEmpty()) text += "Shortened laps: " + shortened;
    if (!removed.IsEmpty()) text += (text.IsEmpty() ? "" : "   ") + wxString("Removed laps: ") + removed;

    return text;
}

void ShortenEditorPanel::ShowResult(const ShortenStats* stats, const wxString& message, bool error) {
    const auto& info = m_shortener->info();

    m_messageLabel->SetLabel(message);
    m_messageLabel->SetForegroundColour(error ? ERROR_COLOR : NOTE_COLOR);

    if (!stats) {
        for (int i = 0; i < 5; i++) m_after[i]->SetLabel(error ? "-" : m_before[i]->GetLabel());
        m_lapsLabel->SetLabel("");
        m_noteLabel->SetLabel("");
        m_cutLabel->SetLabel(error ? "" : "No change");
        Layout();
        return;
    }

    m_after[0]->SetLabel(ActivityShortener::formatTime(stats->elapsed, stats->endSec == info.duration));
    m_after[1]->SetLabel(kilometers(stats->distance));
    m_after[2]->SetLabel(wxString::Format("%zu", stats->lapsNew));
    m_after[3]->SetLabel(wxString::Format("%zu", stats->recordsNew));
    m_after[4]->SetLabel(info.hasSpeed ? speed(stats->maxSpeed) : "-");

    double cut = info.duration - stats->elapsed;
    double fromEnd = info.duration - stats->endSec;
    wxString cutText = "Cut: " + ActivityShortener::formatTime(cut, true);

    if (stats->startSec > 0 && fromEnd > 0) {
        cutText += " (" + ActivityShortener::formatTime(stats->startSec) + " from the start, "
            + ActivityShortener::formatTime(fromEnd, true) + " from the end)";
    }

    m_cutLabel->SetLabel(cutText);

    m_lapsLabel->SetLabel(DescribeLaps(stats->startSec, stats->endSec));

    wxString note;

    if (!stats->notes.empty()) note = stats->notes.front();

    m_noteLabel->SetLabel(note);
    m_noteLabel->Wrap(std::max(300, GetClientSize().GetWidth() - 20));

    Layout();
}

void ShortenEditorPanel::OnTextChanged(wxCommandEvent& event) {
    if (m_updating) return;

    Recalculate();
}

void ShortenEditorPanel::OnTextLostFocus(wxFocusEvent& event) {
    event.Skip();

    if (!m_shortener || m_updating) return;

    // Tidy up what was typed: "5:7" -> "5:07", "" -> default.
    double seconds;

    if (m_startEntry->GetValue().Trim().IsEmpty()) {
        SetEntry(m_startEntry, "0:00");
    } else if (ActivityShortener::parseTime(m_startEntry->GetValue().ToStdString(), seconds)) {
        SetEntry(m_startEntry, ActivityShortener::formatTime(seconds));
    }

    wxString endText = m_endEntry->GetValue().Trim().Trim(false);

    if (endText.IsEmpty()) {
        SetEntry(m_endEntry, m_fullLengthText);
    } else if (endText != m_fullLengthText && ActivityShortener::parseTime(endText.ToStdString(), seconds)) {
        SetEntry(m_endEntry, seconds >= m_shortener->info().duration ? m_fullLengthText : ActivityShortener::formatTime(seconds));
    }

    Recalculate();
}

void ShortenEditorPanel::OnResetStart(wxCommandEvent&) {
    SetEntry(m_startEntry, "0:00");
    Recalculate();
}

void ShortenEditorPanel::OnResetEnd(wxCommandEvent&) {
    SetEntry(m_endEntry, m_fullLengthText);
    Recalculate();
}

void ShortenEditorPanel::OnResetAll(wxCommandEvent&) {
    SetEntry(m_startEntry, "0:00");
    SetEntry(m_endEntry, m_fullLengthText);
    Recalculate();
}

void ShortenEditorPanel::OnGraphRange(double start, double end, bool final) {
    if (!m_shortener) return;

    double duration = m_shortener->info().duration;

    SetEntry(m_startEntry, ActivityShortener::formatTime(start));
    SetEntry(m_endEntry, end >= duration ? m_fullLengthText : ActivityShortener::formatTime(end));

    // Keep the dragging smooth: the graphs are already updated by the speed panel itself.
    m_trackPanel->SetRange(start, end);
    Recalculate();
}

void ShortenEditorPanel::OnSave(wxCommandEvent&) {
    if (!m_shortener || !m_valid) return;

    ShortenRange range;
    wxString error;

    if (!ReadRange(range, error)) {
        wxMessageBox(error, "Shorten Activity", wxOK | wxICON_ERROR, this);
        return;
    }

    // "x-shorter.fit", or "x-shorter.fit.7z" for a compressed activity
    const std::string current = m_filePath;
    wxString defaultName = wxString::FromUTF8(darauble::core::FitStem(current) + "-shorter" +
                                              darauble::core::FitExtensionOf(current));

    wxString savePath = FileDialogHelper::GetSaveFile(
        this,
        "Save the shortened activity as",
        defaultName,
        "FIT files (*.fit;*.fit.7z)|*.fit;*.fit.7z|All files (*.*)|*.*",
        FileDialogType::FIT_SAVE,
        DefaultDirType::FIT_FILE_DIR,
        m_filePath
    );

    if (savePath.IsEmpty()) return;

    std::error_code ec;

    if (std::filesystem::exists(savePath.ToStdString(), ec)
        && std::filesystem::equivalent(savePath.ToStdString(), m_filePath, ec)) {
        wxMessageBox("The shortened activity cannot replace the original file. Choose another name.",
                     "Shorten Activity", wxOK | wxICON_WARNING, this);
        return;
    }

    try {
        ShortenStats stats = m_shortener->run(range, std::filesystem::path(savePath.ToStdString()));

        wxMessageBox(wxString::Format("Saved %s\nLength %s, %zu records, %zu laps.",
                                      savePath, ActivityShortener::formatTime(stats.elapsed, stats.endSec == m_shortener->info().duration),
                                      stats.recordsNew, stats.lapsNew),
                     "Shorten Activity", wxOK | wxICON_INFORMATION, this);
    } catch (const std::exception& e) {
        wxMessageBox(wxString("Cannot save: ") + e.what(), "Shorten Activity", wxOK | wxICON_ERROR, this);
    }
}
