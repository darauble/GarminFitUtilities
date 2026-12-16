#pragma once

#include <wx/wx.h>
#include <wx/scrolwin.h>
#include <wx/clrpicker.h>
#include <functional>

class ShareControlPanel : public wxScrolled<wxPanel>
{
public:
    ShareControlPanel(wxWindow* parent);

    enum CropPreset {
        CROP_ORIGINAL = 0,
        CROP_SQUARE = 1,
        CROP_FREE = 2
    };

    enum MetadataLayout {
        LAYOUT_LEFT = 0,
        LAYOUT_RIGHT = 1,
        LAYOUT_BOTTOM_CENTER = 2
    };

    struct MetricSettings {
        bool enabled;
        wxString customLabel;
    };

    // Callback function types
    using BrowseImageCallback = std::function<void()>;
    using TrackSettingsChangedCallback = std::function<void()>;
    using CropSettingsChangedCallback = std::function<void()>;
    using MetadataSettingsChangedCallback = std::function<void()>;
    using SaveImageCallback = std::function<void()>;

    // Set callback functions
    void SetBrowseImageCallback(BrowseImageCallback callback) { m_browseImageCallback = callback; }
    void SetTrackSettingsChangedCallback(TrackSettingsChangedCallback callback) { m_trackSettingsChangedCallback = callback; }
    void SetCropSettingsChangedCallback(CropSettingsChangedCallback callback) { m_cropSettingsChangedCallback = callback; }
    void SetMetadataSettingsChangedCallback(MetadataSettingsChangedCallback callback) { m_metadataSettingsChangedCallback = callback; }
    void SetSaveImageCallback(SaveImageCallback callback) { m_saveImageCallback = callback; }

    // Get current track settings
    double GetTrackScale() const;      // 0.0 to 1.0
    wxColour GetTrackColor() const;
    double GetTrackTransparency() const; // 0.0 to 1.0
    int GetTrackThickness() const;    // 1 to 20 pixels (at original resolution)

    // Get current crop settings
    bool IsCropEnabled() const;
    CropPreset GetCropPreset() const;

    // Get current metadata settings
    bool IsMetadataEnabled() const;
    MetadataLayout GetMetadataLayout() const;
    double GetMetadataFontSize() const; // Returns percentage (0.5-10%)
    wxColour GetMetadataColor() const;

    // Get metric settings
    bool IsDistanceEnabled() const;
    bool IsTimeEnabled() const;
    bool IsSpeedEnabled() const;
    bool IsPaceEnabled() const;
    bool IsHeartRateEnabled() const;
    bool IsAscentEnabled() const;
    bool IsDescentEnabled() const;
    wxString GetDistanceLabel() const;
    wxString GetTimeLabel() const;
    wxString GetSpeedLabel() const;
    wxString GetPaceLabel() const;
    wxString GetHeartRateLabel() const;
    wxString GetAscentLabel() const;
    wxString GetDescentLabel() const;

    // Update status labels
    void SetImageStatus(const wxString& status);
    void SetGPSStatus(const wxString& status);

private:
    void OnBrowseImage(wxCommandEvent& event);
    void OnSaveImage(wxCommandEvent& event);
    void OnScaleChanged(wxCommandEvent& event);
    void OnColorChanged(wxColourPickerEvent& event);
    void OnTransparencyChanged(wxCommandEvent& event);
    void OnThicknessChanged(wxCommandEvent& event);
    void OnCropEnable(wxCommandEvent& event);
    void OnCropPresetChanged(wxCommandEvent& event);
    void OnMetadataEnable(wxCommandEvent& event);
    void OnMetadataLayoutChanged(wxCommandEvent& event);
    void OnMetadataFontSizeChanged(wxCommandEvent& event);
    void OnMetadataColorChanged(wxColourPickerEvent& event);
    void OnMetricChanged(wxCommandEvent& event);
    void OnMetricLabelChanged(wxCommandEvent& event);

    // UI components
    wxButton* m_browseImageButton;
    wxButton* m_saveImageButton;
    wxStaticText* m_imageStatusLabel;
    wxStaticText* m_gpsStatusLabel;

    // Track control components
    wxSlider* m_scaleSlider;
    wxColourPickerCtrl* m_colorPicker;
    wxSlider* m_transparencySlider;
    wxSlider* m_thicknessSlider;
    wxStaticText* m_scaleValue;
    wxStaticText* m_transparencyValue;
    wxStaticText* m_thicknessValue;

    // Crop control components
    wxCheckBox* m_enableCropCheckbox;
    wxRadioButton* m_cropOriginalRadio;
    wxRadioButton* m_cropSquareRadio;
    wxRadioButton* m_cropFreeRadio;

    // Metadata control components
    wxCheckBox* m_enableMetadataCheckbox;
    wxRadioButton* m_layoutLeftRadio;
    wxRadioButton* m_layoutRightRadio;
    wxRadioButton* m_layoutBottomCenterRadio;
    wxSlider* m_metadataFontSizeSlider;
    wxStaticText* m_metadataFontSizeValue;
    wxColourPickerCtrl* m_metadataColorPicker;

    // Metric control components
    wxCheckBox* m_distanceCheckbox;
    wxTextCtrl* m_distanceLabel;
    wxCheckBox* m_timeCheckbox;
    wxTextCtrl* m_timeLabel;
    wxCheckBox* m_speedCheckbox;
    wxTextCtrl* m_speedLabel;
    wxCheckBox* m_paceCheckbox;
    wxTextCtrl* m_paceLabel;
    wxCheckBox* m_heartRateCheckbox;
    wxTextCtrl* m_heartRateLabel;
    wxCheckBox* m_ascentCheckbox;
    wxTextCtrl* m_ascentLabel;
    wxCheckBox* m_descentCheckbox;
    wxTextCtrl* m_descentLabel;

    // Callbacks
    BrowseImageCallback m_browseImageCallback;
    TrackSettingsChangedCallback m_trackSettingsChangedCallback;
    CropSettingsChangedCallback m_cropSettingsChangedCallback;
    MetadataSettingsChangedCallback m_metadataSettingsChangedCallback;
    SaveImageCallback m_saveImageCallback;

    enum
    {
        ID_BrowseImage = 5000,
        ID_SaveImage = 5001,
        ID_ScaleSlider = 5002,
        ID_ColorPicker = 5003,
        ID_TransparencySlider = 5004,
        ID_ThicknessSlider = 5005,
        ID_EnableCrop = 5006,
        ID_CropOriginal = 5007,
        ID_CropSquare = 5008,
        ID_CropFree = 5009,
        ID_EnableMetadata = 5010,
        ID_LayoutLeft = 5011,
        ID_LayoutRight = 5012,
        ID_LayoutBottomCenter = 5013,
        ID_MetadataFontSize = 5014,
        ID_MetadataColor = 5015,
        ID_DistanceCheckbox = 5016,
        ID_DistanceLabel = 5017,
        ID_TimeCheckbox = 5018,
        ID_TimeLabel = 5019,
        ID_SpeedCheckbox = 5020,
        ID_SpeedLabel = 5021,
        ID_PaceCheckbox = 5022,
        ID_PaceLabel = 5023,
        ID_HeartRateCheckbox = 5024,
        ID_HeartRateLabel = 5025,
        ID_AscentCheckbox = 5026,
        ID_AscentLabel = 5027,
        ID_DescentCheckbox = 5028,
        ID_DescentLabel = 5029
    };

    wxDECLARE_EVENT_TABLE();
};
