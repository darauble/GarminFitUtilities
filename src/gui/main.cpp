#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <locale>

#include "MainFrame.hpp"
#include "utils/DataDirectoryResolver.hpp"
#include <sports.hpp>
#include <flags.hpp>

class GarminSportsManagerApp : public wxApp {
public:
    virtual bool OnInit() override;
};

bool GarminSportsManagerApp::OnInit() {
    if (!wxApp::OnInit()) {
        return false;
    }

    // Initialize image handlers
    wxInitAllImageHandlers();

    // Set UTF-8 locale
    std::setlocale(LC_ALL, "");
    // Keep numbers in the C locale: display strings are built with snprintf("%.2f")
    // and persisted to .meta, so they must always use '.' as the decimal separator.
    std::setlocale(LC_NUMERIC, "C");

    // Ensure wxWidgets uses UTF-8 encoding
    wxLocale::AddCatalogLookupPathPrefix(".");

    // Load sports metadata from JSON
    wxString jsonPath = DataDirectoryResolver::FindDataFile("sports-metadata.json");

    if (jsonPath.IsEmpty()) {
        wxMessageDialog dlg(nullptr,
            "Failed to locate sports-metadata.json data file.\n\n"
            "The application data directory could not be found.\n"
            "Please ensure the application is installed correctly.\n\n"
            "Application will now close.",
            "Sports Metadata Loading Error",
            wxOK | wxICON_ERROR | wxCENTRE);
        dlg.ShowModal();
        return false;
    }

    std::string errorMsg;
    if (!darauble::metadata::Sports::LoadMetadata(jsonPath.ToStdString(), errorMsg)) {
        wxMessageDialog dlg(nullptr,
            wxString::Format(
                "Failed to load sports metadata.\n\n"
                "Error details:\n%s\n\n"
                "File path: %s\n\n"
                "Application will now close.",
                wxString::FromUTF8(errorMsg), jsonPath),
            "Sports Metadata Loading Error",
            wxOK | wxICON_ERROR | wxCENTRE);
        dlg.ShowModal();
        return false;
    }

    if (!darauble::metadata::Flags::LoadMetadata(jsonPath.ToStdString(), errorMsg)) {
        wxMessageDialog dlg(nullptr,
            wxString::Format(
                "Failed to load flags metadata.\n\n"
                "Error details:\n%s\n\n"
                "File path: %s\n\n"
                "Application will now close.",
                wxString::FromUTF8(errorMsg), jsonPath),
            "Flags Metadata Loading Error",
            wxOK | wxICON_ERROR | wxCENTRE);
        dlg.ShowModal();
        return false;
    }

    // Create and show the main frame
    MainFrame* frame = new MainFrame();
    frame->Show(true);

    return true;
}

wxIMPLEMENT_APP(GarminSportsManagerApp);