#include "ScanProgress.hpp"

#include "FitArchive.hpp"

#include <wx/dir.h>
#include <wx/filename.h>

#include <algorithm>

namespace {
// The dialog appears only if the load takes longer than this.
constexpr long kShowAfterMs = 500;
// wxProgressDialog::Update() repaints and dispatches events: not for every file.
constexpr long kUpdateEveryMs = 50;
}  // namespace

ScanProgress* ScanProgress::s_active = nullptr;

ScanProgress::ScanProgress(wxWindow* parent, const wxString& rootDir, int passes)
    : m_parent(parent),
      m_total(std::max(1, CountFitFiles(rootDir) * std::max(1, passes))),
      m_previous(s_active) {
    s_active = this;
    m_watch.Start();
}

ScanProgress::~ScanProgress() {
    s_active = m_previous;
    m_dialog.reset();
}

void ScanProgress::Step(const wxString& fileName) {
    if (s_active) s_active->DoStep(fileName);
}

void ScanProgress::DoStep(const wxString& fileName) {
    ++m_done;
    const long now = m_watch.Time();
    if (!m_dialog) {
        if (now < kShowAfterMs) return;
        m_dialog = std::make_unique<wxProgressDialog>(
            "Loading Activities",
            "Checking activity metadata...\n",  // second line: the current file
            m_total, m_parent,
            wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME | wxPD_SMOOTH);
        m_dialog->SetMinSize(m_dialog->FromDIP(wxSize(420, -1)));
        m_dialog->Fit();
    } else if (now - m_lastUpdate < kUpdateEveryMs) {
        return;
    }
    m_lastUpdate = now;
    // Keep below the maximum: reaching it would hide the dialog (wxPD_AUTO_HIDE)
    // while the scans may still run (the count is only an estimate).
    const int value = std::min(m_done, m_total - 1);
    m_dialog->Update(value, wxString::Format("Checking activity metadata (%d of %d)...\n%s",
                                             std::min(m_done, m_total), m_total, fileName));
}

int ScanProgress::CountFitFiles(const wxString& dir) {
    wxDir d(dir);
    if (!d.IsOpened()) return 0;
    int count = 0;
    wxString name;
    // Same flags as the scans: no wxDIR_HIDDEN.
    for (bool cont = d.GetFirst(&name, wxEmptyString, wxDIR_FILES); cont; cont = d.GetNext(&name)) {
        if (darauble::core::IsFitPath(std::string(name.utf8_str()))) ++count;
    }
    for (bool cont = d.GetFirst(&name, wxEmptyString, wxDIR_DIRS); cont; cont = d.GetNext(&name)) {
        count += CountFitFiles(dir + wxFileName::GetPathSeparator() + name);
    }
    return count;
}
