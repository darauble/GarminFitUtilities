#include "SharePanel.hpp"
#include "FitArchive.hpp"
#include "parsers/binary-mapper.hpp"
#include "parsers/coordinates-scanner.hpp"
#include "../../utils/MetadataCache.hpp"
#include "../../utils/FileDialogHelper.hpp"
#include "../../models/ActivityData.hpp"
#include <wx/filename.h>
#include <wx/filedlg.h>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

SharePanel::SharePanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY),
      m_hasImage(false),
      m_hasGPSTrack(false)
{
    m_controlPanel = new ShareControlPanel(this);
    m_imagePanel = new ShareImagePanel(this);

    // Wire up callbacks
    m_controlPanel->SetBrowseImageCallback([this]() { OnBrowseImage(); });
    m_controlPanel->SetTrackSettingsChangedCallback([this]() { OnTrackSettingsChanged(); });
    m_controlPanel->SetCropSettingsChangedCallback([this]() { OnCropSettingsChanged(); });
    m_controlPanel->SetMetadataSettingsChangedCallback([this]() { OnMetadataSettingsChanged(); });
    m_controlPanel->SetSaveImageCallback([this]() { OnSaveImage(); });

    // Layout: horizontal (controls left, image right)
    wxBoxSizer* mainSizer = new wxBoxSizer(wxHORIZONTAL);
    mainSizer->Add(m_controlPanel, 0, wxEXPAND | wxALL, FromDIP(5));
    mainSizer->Add(m_imagePanel, 1, wxEXPAND | wxALL, FromDIP(5));
    SetSizer(mainSizer);
}

SharePanel::~SharePanel()
{
    // Cleanup handled by wxWidgets
}

void SharePanel::OnTabActivated(const std::string& activityFilePath)
{
    if (!activityFilePath.empty() && activityFilePath != m_currentActivityPath) {
        m_currentActivityPath = activityFilePath;
        LoadGPSTrackFromActivity(activityFilePath);

        if (m_hasGPSTrack && m_hasImage) {
            AutoDrawTrack();
        }
    }
}

void SharePanel::OnTabDeactivated()
{
    // Nothing to do on deactivation
}

void SharePanel::OnBrowseImage()
{
    wxString filepath = FileDialogHelper::GetOpenFile(
        this,
        "Choose background image",
        "Image files (*.png;*.jpg;*.jpeg)|*.png;*.jpg;*.jpeg",
        FileDialogType::IMAGE_BROWSE,
        DefaultDirType::USER_HOME
    );

    if (filepath.IsEmpty()) {
        return;  // User cancelled
    }

    wxFileName fileInfo(filepath);
    if (m_imagePanel->LoadImage(filepath)) {
        m_hasImage = true;
        m_controlPanel->SetImageStatus("Image: " + fileInfo.GetFullName());
        if (m_hasGPSTrack) {
            AutoDrawTrack();
        }
    } else {
        m_hasImage = false;
        m_controlPanel->SetImageStatus("Failed to load image");
    }
}

void SharePanel::OnTrackSettingsChanged()
{
    if (m_hasImage && m_hasGPSTrack) {
        AutoDrawTrack();
    }
}

void SharePanel::OnSaveImage()
{
    if (!m_hasImage) {
        wxMessageBox("Please load an image first", "No Image", wxOK | wxICON_WARNING, this);
        return;
    }

    wxString savePath = FileDialogHelper::GetSaveFile(
        this,
        "Save composite image",
        "composite",
        "PNG files (*.png)|*.png|JPEG files (*.jpg)|*.jpg",
        FileDialogType::IMAGE_SAVE,
        DefaultDirType::USER_HOME
    );

    if (savePath.IsEmpty()) {
        return;  // User cancelled
    }

    if (m_imagePanel->SaveCompositeImage(savePath)) {
        wxMessageBox("Image saved successfully", "Success", wxOK | wxICON_INFORMATION, this);
    } else {
        wxMessageBox("Failed to save image", "Error", wxOK | wxICON_ERROR, this);
    }
}

void SharePanel::LoadGPSTrackFromActivity(const std::string& fitFilePath)
{
    if (!fs::exists(fitFilePath)) {
        m_hasGPSTrack = false;
        m_controlPanel->SetGPSStatus("Activity file not found");
        std::cout << "SharePanel: FIT file not found: " << fitFilePath << std::endl;
        return;
    }

    try {
        std::vector<int32_t> latitudes, longitudes;

        darauble::BinaryMapper mapper{fs::path(fitFilePath)};
        darauble::CoordinatesScanner scanner{mapper, FIT_SPORT_ALL, latitudes, longitudes};
        scanner.scan();

        // Convert to GPSPoint vector
        m_gpsTrack.clear();
        m_gpsTrack.reserve(latitudes.size());

        for (size_t i = 0; i < latitudes.size() && i < longitudes.size(); ++i) {
            if (latitudes[i] != FIT_SINT32_INVALID && longitudes[i] != FIT_SINT32_INVALID) {
                GPSPoint point;
                point.latitude = latitudes[i] / 11930464.7111;  // Convert from semicircles to degrees
                point.longitude = longitudes[i] / 11930464.7111;
                point.altitude = 0.0;
                point.timestamp = 0;
                m_gpsTrack.push_back(point);
            }
        }

        if (!m_gpsTrack.empty()) {
            m_hasGPSTrack = true;
            wxFileName fileName(fitFilePath);
            m_controlPanel->SetGPSStatus(
                wxString::Format("Track: %d points from %s",
                    static_cast<int>(m_gpsTrack.size()),
                    fileName.GetFullName())
            );
            std::cout << "SharePanel: Loaded " << m_gpsTrack.size() << " GPS points from "
                     << fileName.GetFullName().ToStdString() << std::endl;

            // Load activity metadata from cache
            ActivityDisplayData displayData;
            if (MetadataCache::LoadFromCache(wxString(fitFilePath), displayData)) {
                m_activityName = displayData.name;
                m_activityDate = displayData.date;
                m_sportIcon = displayData.sportIcon;
                m_distance = displayData.distance;
                m_duration = displayData.duration;
                m_heartRate = displayData.heartRate;

                // Split speedPace at ", " - first part is speed, second is pace
                wxString speedPace = displayData.speedPace;
                int commaPos = speedPace.Find(", ");
                if (commaPos != wxNOT_FOUND) {
                    m_speed = speedPace.Mid(0, commaPos);
                    m_pace = speedPace.Mid(commaPos + 2); // Skip ", "
                } else {
                    // If no comma found, use the whole string for both
                    m_speed = speedPace;
                    m_pace = speedPace;
                }

                m_ascent = displayData.ascent;
                m_descent = displayData.descent;

                std::cout << "SharePanel: Loaded metadata: " << m_activityName.ToStdString()
                         << " on " << m_activityDate.ToStdString() << std::endl;
            } else {
                // Fallback to filename if cache not available
                m_activityName = wxString::FromUTF8(darauble::core::FitStem(std::string(fileName.GetFullPath().utf8_str())));
                m_activityDate = "";
                m_sportIcon = "";
                m_distance = "";
                m_duration = "";
                m_speed = "";
                m_pace = "";
                m_heartRate = "";
                m_ascent = "";
                m_descent = "";
            }

            if (m_hasImage) {
                AutoDrawTrack();
            }
        } else {
            m_hasGPSTrack = false;
            m_controlPanel->SetGPSStatus("No GPS data in activity");
            std::cout << "SharePanel: No GPS data found in activity" << std::endl;
        }
    } catch (const std::exception& e) {
        m_hasGPSTrack = false;
        m_controlPanel->SetGPSStatus("Error loading GPS track");
        std::cout << "SharePanel: Failed to load GPS: " << e.what() << std::endl;
    }
}

void SharePanel::AutoDrawTrack()
{
    if (!m_hasImage || !m_hasGPSTrack || m_gpsTrack.empty()) {
        return;
    }

    double scale = m_controlPanel->GetTrackScale();
    wxColour color = m_controlPanel->GetTrackColor();
    double transparency = m_controlPanel->GetTrackTransparency();
    double thickness = m_controlPanel->GetTrackThickness();

    m_imagePanel->DrawGPSTrack(m_gpsTrack, scale, color, transparency, thickness);
}

void SharePanel::ClearTrack()
{
    m_imagePanel->ClearImage();
    m_gpsTrack.clear();
    m_hasGPSTrack = false;
}

void SharePanel::OnCropSettingsChanged()
{
    bool cropEnabled = m_controlPanel->IsCropEnabled();
    ShareControlPanel::CropPreset preset = m_controlPanel->GetCropPreset();

    // Convert enum to ShareImagePanel enum
    ShareImagePanel::CropPreset imagePreset = ShareImagePanel::CROP_ORIGINAL;
    switch (preset) {
        case ShareControlPanel::CROP_SQUARE:
            imagePreset = ShareImagePanel::CROP_SQUARE;
            break;
        case ShareControlPanel::CROP_FREE:
            imagePreset = ShareImagePanel::CROP_FREE;
            break;
        default:
            imagePreset = ShareImagePanel::CROP_ORIGINAL;
            break;
    }

    m_imagePanel->SetCropEnabled(cropEnabled);
    m_imagePanel->SetCropPreset(imagePreset);
}

void SharePanel::OnMetadataSettingsChanged()
{
    if (!m_hasImage) {
        return;
    }

    bool metadataEnabled = m_controlPanel->IsMetadataEnabled();
    ShareControlPanel::MetadataLayout layout = m_controlPanel->GetMetadataLayout();
    double fontSize = m_controlPanel->GetMetadataFontSize();
    wxColour textColor = m_controlPanel->GetMetadataColor();

    // Get metric settings
    bool distanceEnabled = m_controlPanel->IsDistanceEnabled();
    bool timeEnabled = m_controlPanel->IsTimeEnabled();
    bool speedEnabled = m_controlPanel->IsSpeedEnabled();
    bool paceEnabled = m_controlPanel->IsPaceEnabled();
    bool heartRateEnabled = m_controlPanel->IsHeartRateEnabled();
    bool ascentEnabled = m_controlPanel->IsAscentEnabled();
    bool descentEnabled = m_controlPanel->IsDescentEnabled();
    wxString distanceLabel = m_controlPanel->GetDistanceLabel();
    wxString timeLabel = m_controlPanel->GetTimeLabel();
    wxString speedLabel = m_controlPanel->GetSpeedLabel();
    wxString paceLabel = m_controlPanel->GetPaceLabel();
    wxString heartRateLabel = m_controlPanel->GetHeartRateLabel();
    wxString ascentLabel = m_controlPanel->GetAscentLabel();
    wxString descentLabel = m_controlPanel->GetDescentLabel();

    // Pass metadata to image panel
    m_imagePanel->SetMetadataEnabled(metadataEnabled);
    m_imagePanel->SetMetadataLayout(static_cast<int>(layout));
    m_imagePanel->SetMetadataFontSize(fontSize);
    m_imagePanel->SetMetadataColor(textColor);
    m_imagePanel->SetMetadata(m_activityName, m_activityDate, m_sportIcon);

    // Pass metric data (Speed and Pace now use separate values)
    m_imagePanel->SetMetrics(distanceEnabled, m_distance, distanceLabel,
                             timeEnabled, m_duration, timeLabel,
                             speedEnabled, m_speed, speedLabel,
                             paceEnabled, m_pace, paceLabel,
                             heartRateEnabled, m_heartRate, heartRateLabel,
                             ascentEnabled, m_ascent, ascentLabel,
                             descentEnabled, m_descent, descentLabel);

    m_imagePanel->Refresh();
}
