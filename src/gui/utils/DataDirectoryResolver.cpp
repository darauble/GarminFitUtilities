#include "DataDirectoryResolver.hpp"
#include "../../core/DataDirectoryResolver.hpp"

// Thin wxString adapter over darauble::core::DataDirectoryResolver so the GUI and
// the TUI resolve the data directory identically.

wxString DataDirectoryResolver::GetDataDirectory() {
    return wxString::FromUTF8(darauble::core::DataDirectoryResolver::GetDataDirectory());
}

wxString DataDirectoryResolver::FindDataFile(const wxString& relativePath) {
    return wxString::FromUTF8(
        darauble::core::DataDirectoryResolver::FindDataFile(relativePath.ToStdString(wxConvUTF8)));
}

std::vector<wxString> DataDirectoryResolver::GetSearchPaths() {
    std::vector<wxString> out;
    for (const auto& p : darauble::core::DataDirectoryResolver::GetSearchPaths()) {
        out.push_back(wxString::FromUTF8(p));
    }
    return out;
}

bool DataDirectoryResolver::IsValidDataDirectory(const wxString& path) {
    // Retained for API compatibility; the core resolver performs its own validation.
    // Re-implement the marker check here to preserve prior public behaviour.
    if (path.IsEmpty()) return false;
    wxString marker = path;
    if (!marker.EndsWith("/")) marker += "/";
    marker += "osmconf.ini";
    return wxFileExists(marker);
}

wxString DataDirectoryResolver::GetUserConfiguredPath() {
    // Preserved for compatibility; delegates to the same setting the core uses.
    return wxString::FromUTF8(darauble::core::DataDirectoryResolver::GetDataDirectory());
}
