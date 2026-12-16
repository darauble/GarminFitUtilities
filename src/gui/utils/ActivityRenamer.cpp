#include "ActivityRenamer.hpp"
#include "MetadataCache.hpp"
#include "../models/ActivityData.hpp"

bool ActivityRenamer::RenameActivity(wxWindow* parent,
                                     const wxString& fitFilePath,
                                     const wxString& currentName,
                                     std::function<void(const wxString&)> onRenamed) {
    // Show text entry dialog
    wxTextEntryDialog dialog(parent,
                             "Edit activity name:",
                             "Edit Name",
                             currentName,
                             wxOK | wxCANCEL | wxCENTRE);

    if (dialog.ShowModal() != wxID_OK) {
        return false;  // User cancelled
    }

    wxString newName = dialog.GetValue();
    if (newName == currentName) {
        return false;  // No change
    }

    // Update metadata cache
    if (!UpdateMetadataCache(fitFilePath, newName)) {
        wxMessageBox("Failed to update activity name in cache.",
                     "Rename Error",
                     wxOK | wxICON_ERROR,
                     parent);
        return false;
    }

    // Notify caller of successful rename
    if (onRenamed) {
        onRenamed(newName);
    }

    return true;
}

bool ActivityRenamer::UpdateMetadataCache(const wxString& fitFilePath, const wxString& newName) {
    // Read existing metadata
    wxString metaPath = MetadataCache::GetMetaFilePath(fitFilePath);

    if (wxFileExists(metaPath)) {
        // Load existing metadata
        ActivityDisplayData tempData;
        if (MetadataCache::LoadFromCache(fitFilePath, tempData)) {
            // Update only the name
            tempData.name = newName;
            // Save back with all existing fields but updated name
            return MetadataCache::SaveToCache(fitFilePath, tempData, false);
        }
        return false;
    } else {
        // Create new metadata file with just the name
        ActivityDisplayData tempData;
        tempData.name = newName;
        tempData.fullPath = fitFilePath;
        return MetadataCache::SaveToCache(fitFilePath, tempData, false);
    }
}
