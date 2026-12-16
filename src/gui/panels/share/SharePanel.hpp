#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <memory>
#include <vector>
#include <string>
#include "../../interfaces/IActivityPanel.hpp"
#include "../GPSTypes.hpp"
#include "ShareControlPanel.hpp"
#include "ShareImagePanel.hpp"

class SharePanel : public wxPanel, public IActivityPanel {
public:
    SharePanel(wxWindow* parent);
    virtual ~SharePanel();

    // IActivityPanel interface
    void OnTabActivated(const std::string& activityFilePath) override;
    void OnTabDeactivated() override;

private:
    // UI Components
    ShareControlPanel* m_controlPanel;
    ShareImagePanel* m_imagePanel;

    // Data
    std::vector<GPSPoint> m_gpsTrack;
    std::string m_currentActivityPath;
    wxString m_activityName;
    wxString m_activityDate;
    wxString m_sportIcon;
    wxString m_distance;
    wxString m_duration;
    wxString m_speed;
    wxString m_pace;
    wxString m_heartRate;
    wxString m_ascent;
    wxString m_descent;
    bool m_hasImage;
    bool m_hasGPSTrack;

    // Callbacks from controls
    void OnBrowseImage();
    void OnTrackSettingsChanged();
    void OnCropSettingsChanged();
    void OnMetadataSettingsChanged();
    void OnSaveImage();

    // Helpers
    void LoadGPSTrackFromActivity(const std::string& fitFilePath);
    void AutoDrawTrack();
    void ClearTrack();
};
