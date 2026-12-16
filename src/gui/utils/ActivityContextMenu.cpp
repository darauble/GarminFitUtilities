#include "ActivityContextMenu.hpp"
#include "../models/ActivityData.hpp"
#include "../interfaces/IFileOperations.hpp"
#include "FileDialogHelper.hpp"
#include "ActivityFlagToggler.hpp"
#include "CompressActions.hpp"
#include "FitArchive.hpp"
#include "metadata/flags.hpp"
#include "parsers/binary-mapper.hpp"
#include "parsers/gpx-export-scanner.hpp"
#include "writers/gpx-writer.hpp"
#include <wx/filename.h>
#include <algorithm>

namespace {
    enum {
        ID_OPEN_FOLDER = wxID_HIGHEST + 2000,
        ID_EXPORT_GPX,
        ID_COMPRESS
    };
}

void ActivityContextMenu::Show(wxWindow* parent,
                               const ActivityDisplayData& activity,
                               std::function<void(const std::vector<std::string>&)> onFlagsChanged) {
    wxMenu menu;
    menu.Append(ID_OPEN_FOLDER, "Open Containing Folder...");
    menu.Append(ID_EXPORT_GPX, "Export to GPX...");
    const bool compressed = darauble::core::IsCompressedFitPath(std::string(activity.fullPath.utf8_str()));
    menu.Append(ID_COMPRESS, compressed ? "Compressed" : "Compress",
                "Compress the FIT file in place (x.fit -> x.fit.7z)");
    menu.Enable(ID_COMPRESS, !compressed);
    menu.AppendSeparator();

    wxMenu* flagsMenu = new wxMenu();

    std::vector<std::pair<std::string, darauble::metadata::FlagMetadata>> sortedFlags(
        darauble::metadata::Flags::flagMetadata.begin(),
        darauble::metadata::Flags::flagMetadata.end());
    std::sort(sortedFlags.begin(), sortedFlags.end(),
              [](const auto& a, const auto& b) { return a.second.name < b.second.name; });

    for (const auto& [flagId, meta] : sortedFlags) {
        int itemId = wxWindow::NewControlId();
        wxMenuItem* item = flagsMenu->AppendCheckItem(itemId, wxString::FromUTF8(meta.name));
        item->Check(activity.HasFlag(flagId));

        flagsMenu->Bind(wxEVT_MENU, [parent, activity, flagId, onFlagsChanged](wxCommandEvent&) {
            std::vector<std::string> newFlags = activity.flags;
            if (activity.HasFlag(flagId)) {
                newFlags.erase(std::remove(newFlags.begin(), newFlags.end(), flagId), newFlags.end());
            } else {
                newFlags.push_back(flagId);
            }

            if (ActivityFlagToggler::SetFlags(parent, activity.fullPath, newFlags) && onFlagsChanged) {
                onFlagsChanged(newFlags);
            }
        }, itemId);
    }

    menu.AppendSubMenu(flagsMenu, "Flags");

    menu.Bind(wxEVT_MENU, [parent, activity](wxCommandEvent&) {
        wxFileName fileName(activity.fullPath);
        IFileOperations::OpenInFileManager(fileName.GetPath(), fileName.GetFullName());
    }, ID_OPEN_FOLDER);

    menu.Bind(wxEVT_MENU, [parent, activity](wxCommandEvent&) {
        std::string fitPath = activity.fullPath.ToStdString();

        wxString defaultGpxName =
            wxString::FromUTF8(darauble::core::FitStem(std::string(activity.fullPath.utf8_str()))) + ".gpx";

        wxString gpxPathWx = FileDialogHelper::GetSaveFile(
            parent,
            "Export to GPX",
            defaultGpxName,
            "GPX files (*.gpx)|*.gpx",
            FileDialogType::GPX_EXPORT,
            DefaultDirType::FIT_FILE_DIR,
            activity.fullPath
        );

        if (gpxPathWx.IsEmpty()) {
            return;
        }

        std::string gpxPath = gpxPathWx.ToStdString();

        try {
            darauble::BinaryMapper mapper(fitPath);
            darauble::GpxExportScanner scanner(mapper);
            scanner.scan();

            if (!scanner.hasValidData()) {
                wxMessageBox("This activity does not contain GPS coordinate data.",
                            "Export Failed", wxOK | wxICON_ERROR);
                return;
            }

            std::string errorMsg;
            if (!darauble::GpxWriter::write(scanner.getTracks(), gpxPath, errorMsg)) {
                wxMessageBox("Failed to write GPX file:\n" + errorMsg,
                            "Export Failed", wxOK | wxICON_ERROR);
                return;
            }

            wxMessageBox("Activity exported successfully!", "Export Complete", wxOK | wxICON_INFORMATION);
        }
        catch (const std::exception& e) {
            wxMessageBox("Export failed: " + std::string(e.what()),
                        "Error", wxOK | wxICON_ERROR);
        }
    }, ID_EXPORT_GPX);

    menu.Bind(wxEVT_MENU, [parent, activity](wxCommandEvent&) {
        CompressActions::CompressActivity(parent, activity.fullPath);
    }, ID_COMPRESS);

    parent->PopupMenu(&menu);
}
