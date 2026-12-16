#include "FileDialogHelper.hpp"
#include "SettingsManager.hpp"
#include <wx/stdpaths.h>

wxString FileDialogHelper::GetOpenFile(
    wxWindow* parent,
    const wxString& title,
    const wxString& wildcard,
    FileDialogType dialogType,
    DefaultDirType defaultType,
    const wxString& contextPath
) {
    // Load remembered directory
    wxString key = GetConfigKey(dialogType);
    wxString lastDir = SettingsManager::Instance().GetString(key, wxEmptyString);

    // Validate directory exists, otherwise use default
    wxString defaultDir;
    if (!lastDir.IsEmpty() && wxDirExists(lastDir)) {
        defaultDir = lastDir;
    } else {
        defaultDir = ResolveDefaultDirectory(dialogType, defaultType, contextPath);
    }

    // Show dialog
    wxFileDialog dialog(parent, title, defaultDir, wxEmptyString, wildcard,
                       wxFD_OPEN | wxFD_FILE_MUST_EXIST);

    if (dialog.ShowModal() != wxID_OK) {
        return wxEmptyString;
    }

    wxString selectedPath = dialog.GetPath();

    // Extract and save directory if different from what was opened
    wxFileName file(selectedPath);
    wxString selectedDir = file.GetPath();

    if (selectedDir != defaultDir) {
        SaveDirectory(dialogType, selectedDir);
    }

    return selectedPath;
}

wxString FileDialogHelper::GetSaveFile(
    wxWindow* parent,
    const wxString& title,
    const wxString& defaultFilename,
    const wxString& wildcard,
    FileDialogType dialogType,
    DefaultDirType defaultType,
    const wxString& contextPath
) {
    // Load remembered directory
    wxString key = GetConfigKey(dialogType);
    wxString lastDir = SettingsManager::Instance().GetString(key, wxEmptyString);

    // Validate directory exists, otherwise use default
    wxString defaultDir;
    if (!lastDir.IsEmpty() && wxDirExists(lastDir)) {
        defaultDir = lastDir;
    } else {
        defaultDir = ResolveDefaultDirectory(dialogType, defaultType, contextPath);
    }

    // Show dialog
    wxFileDialog dialog(parent, title, defaultDir, defaultFilename, wildcard,
                       wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (dialog.ShowModal() != wxID_OK) {
        return wxEmptyString;
    }

    wxString selectedPath = dialog.GetPath();

    // Extract and save directory if different from what was opened
    wxFileName file(selectedPath);
    wxString selectedDir = file.GetPath();

    if (selectedDir != defaultDir) {
        SaveDirectory(dialogType, selectedDir);
    }

    return selectedPath;
}

wxString FileDialogHelper::ResolveDefaultDirectory(
    FileDialogType dialogType,
    DefaultDirType defaultType,
    const wxString& contextPath
) {
    if (defaultType == DefaultDirType::FIT_FILE_DIR && !contextPath.IsEmpty()) {
        wxFileName fitFile(contextPath);
        if (fitFile.FileExists()) {
            return fitFile.GetPath();
        }
    }

    // Fallback to user documents directory
    return wxStandardPaths::Get().GetDocumentsDir();
}

void FileDialogHelper::SaveDirectory(FileDialogType dialogType, const wxString& path) {
    wxString key = GetConfigKey(dialogType);
    SettingsManager::Instance().SetString(key, path);
    // SettingsManager::SetString() already calls Flush(), ensuring immediate persistence
}

wxString FileDialogHelper::GetConfigKey(FileDialogType dialogType) {
    switch (dialogType) {
        case FileDialogType::GPX_EXPORT:
            return "/last_directory/gpx_export";
        case FileDialogType::GPX_IMPORT:
            return "/last_directory/gpx_import";
        case FileDialogType::IMAGE_BROWSE:
            return "/last_directory/image_browse";
        case FileDialogType::IMAGE_SAVE:
            return "/last_directory/image_save";
        case FileDialogType::FIT_SAVE:
            return "/last_directory/fit_save";
        case FileDialogType::OSM_FILE:
            return "/last_directory/osm_file";
        default:
            return wxEmptyString;
    }
}
