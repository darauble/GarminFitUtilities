#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <memory>
#include <optional>
#include <string>

#include "ActivityShortener.hpp"
#include "ShortenGraphPanels.hpp"

// "Shorten Activity" editor: cut the beginning and/or the end of the activity
// (e.g. the timer was left running after the workout). The panel is a section of
// the Editor tab.
class ShortenEditorPanel : public wxPanel {
public:
    ShortenEditorPanel(wxWindow* parent);

    void SetFile(const std::string& filePath);
    void Clear();

private:
    void OnTextChanged(wxCommandEvent& event);
    void OnTextLostFocus(wxFocusEvent& event);
    void OnResetStart(wxCommandEvent& event);
    void OnResetEnd(wxCommandEvent& event);
    void OnResetAll(wxCommandEvent& event);
    void OnSave(wxCommandEvent& event);
    void OnGraphRange(double start, double end, bool final);

    // Read the entries, calculate the result and update the graphs and the summary.
    void Recalculate();
    bool ReadRange(darauble::ShortenRange& range, wxString& error);
    void ShowResult(const darauble::ShortenStats* stats, const wxString& message, bool error);
    wxString DescribeLaps(double start, double end) const;
    void SetEntry(wxTextCtrl* entry, const wxString& text);
    void MarkInvalid(wxTextCtrl* entry, bool invalid);

    // Entries
    wxTextCtrl* m_startEntry {nullptr};
    wxTextCtrl* m_endEntry {nullptr};
    wxButton* m_resetStartButton {nullptr};
    wxButton* m_resetEndButton {nullptr};
    wxStaticText* m_cutLabel {nullptr};

    // Graphs
    ShortenSpeedPanel* m_speedPanel {nullptr};
    ShortenTrackPanel* m_trackPanel {nullptr};

    // Results: "Before" and "After" columns
    wxStaticText* m_before[5] {};
    wxStaticText* m_after[5] {};
    wxStaticText* m_lapsLabel {nullptr};
    wxStaticText* m_messageLabel {nullptr};
    wxStaticText* m_noteLabel {nullptr};

    wxButton* m_resetButton {nullptr};
    wxButton* m_saveButton {nullptr};

    std::unique_ptr<darauble::ActivityShortener> m_shortener;
    std::string m_filePath;
    wxString m_fullLengthText;
    bool m_updating {false};
    bool m_valid {false};
};
