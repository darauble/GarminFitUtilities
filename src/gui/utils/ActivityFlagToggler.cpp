#include "ActivityFlagToggler.hpp"
#include "MetadataCache.hpp"
#include "../models/ActivityData.hpp"

bool ActivityFlagToggler::SetFlags(wxWindow* parent,
                                   const wxString& fitFilePath,
                                   const std::vector<std::string>& newFlags) {
    wxString metaPath = MetadataCache::GetMetaFilePath(fitFilePath);

    bool saved;
    if (wxFileExists(metaPath)) {
        ActivityDisplayData tempData;
        if (!MetadataCache::LoadFromCache(fitFilePath, tempData)) {
            saved = false;
        } else {
            tempData.flags = newFlags;
            saved = MetadataCache::SaveToCache(fitFilePath, tempData, false);
        }
    } else {
        ActivityDisplayData tempData;
        tempData.flags = newFlags;
        tempData.fullPath = fitFilePath;
        saved = MetadataCache::SaveToCache(fitFilePath, tempData, false);
    }

    if (!saved) {
        wxMessageBox("Failed to update activity flags in cache.",
                     "Flag Update Error",
                     wxOK | wxICON_ERROR,
                     parent);
    }

    return saved;
}
