#include "CompressActions.hpp"

#include "FitArchive.hpp"
#include "../../core/MetadataCache.hpp"

#include <wx/progdlg.h>
#include <wx/utils.h>

#include <filesystem>

wxDEFINE_EVENT(EVT_ACTIVITY_FILES_CHANGED, wxCommandEvent);

namespace {

std::filesystem::path ToPath(const wxString& s) {
    return std::filesystem::path(std::string(s.utf8_str()));
}

wxString FromPath(const std::filesystem::path& p) {
    return wxString::FromUTF8(p.string());
}

wxString HumanSize(uintmax_t n) {
    if (n >= 1024 * 1024) return wxString::Format("%.1f MiB", n / (1024.0 * 1024.0));
    if (n >= 1024) return wxString::Format("%.1f KiB", n / 1024.0);
    return wxString::Format("%llu B", static_cast<unsigned long long>(n));
}

} // namespace

void CompressActions::NotifyFilesChanged(wxWindow* w) {
    wxWindow* top = w ? wxGetTopLevelParent(w) : nullptr;
    if (!top) top = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
    if (!top) return;
    wxCommandEvent* evt = new wxCommandEvent(EVT_ACTIVITY_FILES_CHANGED);
    top->GetEventHandler()->QueueEvent(evt);
}

bool CompressActions::CompressActivity(wxWindow* parent, const wxString& fitPath) {
    darauble::core::CompressResult r;
    {
        wxBusyCursor busy;
        r = darauble::core::CompressFitFile(ToPath(fitPath));
        if (r.ok) darauble::core::MetadataCache::StampCompressed(r.output.string());
    }
    if (!r.ok) {
        wxMessageBox(wxString::FromUTF8(r.message), "Compress Failed", wxOK | wxICON_ERROR, parent);
        return false;
    }
    NotifyFilesChanged(parent);
    return true;
}

void CompressActions::CompressDirectory(wxWindow* parent, const wxString& directory) {
    std::vector<std::filesystem::path> files;
    {
        wxBusyCursor busy;
        files = darauble::core::FindUncompressedFits(ToPath(directory), true);
    }
    if (files.empty()) {
        wxMessageBox("There are no uncompressed FIT files in\n" + directory + "\nor its subfolders.",
                     "Compress", wxOK | wxICON_INFORMATION, parent);
        return;
    }

    wxString question = wxString::Format(
        "Compress %zu FIT file(s) in\n%s\nand its subfolders?\n\n"
        "Each x.fit becomes x.fit.7z (7-Zip, highest compression). The archive is\n"
        "verified before the original .fit is removed.",
        files.size(), directory);
    if (wxMessageBox(question, "Compress", wxYES_NO | wxICON_QUESTION, parent) != wxYES) {
        return;
    }

    wxProgressDialog progress("Compressing", "Compressing activities...", static_cast<int>(files.size()),
                              parent,
                              wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME |
                                  wxPD_REMAINING_TIME);

    int done = 0;
    uintmax_t before = 0, after = 0;
    wxArrayString failures;
    bool cancelled = false;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!progress.Update(static_cast<int>(i), "Compressing " + FromPath(files[i].filename()))) {
            cancelled = true;
            break;
        }
        darauble::core::CompressResult r = darauble::core::CompressFitFile(files[i]);
        if (r.ok) {
            darauble::core::MetadataCache::StampCompressed(r.output.string());
            ++done;
            before += r.originalSize;
            after += r.compressedSize;
        } else {
            failures.Add(wxString::FromUTF8(r.message));
        }
    }
    progress.Update(static_cast<int>(files.size()));

    if (done > 0) NotifyFilesChanged(parent);

    wxString summary;
    if (cancelled) summary << "Cancelled.\n\n";
    summary << wxString::Format("%d of %zu file(s) compressed", done, files.size());
    if (done > 0) {
        summary << wxString::Format(": %s -> %s (%.0f%%)", HumanSize(before), HumanSize(after),
                                    before ? 100.0 * after / before : 0.0);
    }
    summary << ".";
    if (!failures.IsEmpty()) {
        summary << wxString::Format("\n\n%zu failed:\n", failures.size());
        const size_t shown = std::min<size_t>(failures.size(), 10);
        for (size_t i = 0; i < shown; ++i) summary << failures[i] << "\n";
        if (failures.size() > shown) summary << "...\n";
    }
    wxMessageBox(summary, "Compress", wxOK | (failures.IsEmpty() ? wxICON_INFORMATION : wxICON_WARNING),
                 parent);
}
