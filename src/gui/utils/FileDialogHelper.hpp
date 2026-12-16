#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/filename.h>

enum class FileDialogType {
    GPX_EXPORT,
    GPX_IMPORT,
    IMAGE_BROWSE,
    IMAGE_SAVE,
    FIT_SAVE,
    OSM_FILE,
};

enum class DefaultDirType {
    FIT_FILE_DIR,   // Use directory of provided context file path
    USER_HOME,      // Use system's documents directory
};

class FileDialogHelper {
public:
    // Get file for opening (wxFD_OPEN | wxFD_FILE_MUST_EXIST)
    static wxString GetOpenFile(
        wxWindow* parent,
        const wxString& title,
        const wxString& wildcard,
        FileDialogType dialogType,
        DefaultDirType defaultType,
        const wxString& contextPath = wxEmptyString
    );

    // Get file for saving (wxFD_SAVE | wxFD_OVERWRITE_PROMPT)
    static wxString GetSaveFile(
        wxWindow* parent,
        const wxString& title,
        const wxString& defaultFilename,
        const wxString& wildcard,
        FileDialogType dialogType,
        DefaultDirType defaultType,
        const wxString& contextPath = wxEmptyString
    );

private:
    // Resolve default directory based on strategy
    static wxString ResolveDefaultDirectory(
        FileDialogType dialogType,
        DefaultDirType defaultType,
        const wxString& contextPath
    );

    // Persist selected directory to settings
    static void SaveDirectory(FileDialogType dialogType, const wxString& path);

    // Get config key for dialog type
    static wxString GetConfigKey(FileDialogType dialogType);
};
