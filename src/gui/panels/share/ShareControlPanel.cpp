#include "ShareControlPanel.hpp"
#include <wx/statline.h>
#include <wx/config.h>

wxBEGIN_EVENT_TABLE(ShareControlPanel, wxScrolled<wxPanel>)
    EVT_BUTTON(ID_BrowseImage, ShareControlPanel::OnBrowseImage)
    EVT_BUTTON(ID_SaveImage, ShareControlPanel::OnSaveImage)
    EVT_SLIDER(ID_ScaleSlider, ShareControlPanel::OnScaleChanged)
    EVT_COLOURPICKER_CHANGED(ID_ColorPicker, ShareControlPanel::OnColorChanged)
    EVT_SLIDER(ID_TransparencySlider, ShareControlPanel::OnTransparencyChanged)
    EVT_SLIDER(ID_ThicknessSlider, ShareControlPanel::OnThicknessChanged)
    EVT_CHECKBOX(ID_EnableCrop, ShareControlPanel::OnCropEnable)
    EVT_RADIOBUTTON(ID_CropOriginal, ShareControlPanel::OnCropPresetChanged)
    EVT_RADIOBUTTON(ID_CropSquare, ShareControlPanel::OnCropPresetChanged)
    EVT_RADIOBUTTON(ID_CropFree, ShareControlPanel::OnCropPresetChanged)
    EVT_CHECKBOX(ID_EnableMetadata, ShareControlPanel::OnMetadataEnable)
    EVT_RADIOBUTTON(ID_LayoutLeft, ShareControlPanel::OnMetadataLayoutChanged)
    EVT_RADIOBUTTON(ID_LayoutRight, ShareControlPanel::OnMetadataLayoutChanged)
    EVT_RADIOBUTTON(ID_LayoutBottomCenter, ShareControlPanel::OnMetadataLayoutChanged)
    EVT_SLIDER(ID_MetadataFontSize, ShareControlPanel::OnMetadataFontSizeChanged)
    EVT_COLOURPICKER_CHANGED(ID_MetadataColor, ShareControlPanel::OnMetadataColorChanged)
    EVT_CHECKBOX(ID_DistanceCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_DistanceLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_TimeCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_TimeLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_SpeedCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_SpeedLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_PaceCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_PaceLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_HeartRateCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_HeartRateLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_AscentCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_AscentLabel, ShareControlPanel::OnMetricLabelChanged)
    EVT_CHECKBOX(ID_DescentCheckbox, ShareControlPanel::OnMetricChanged)
    EVT_TEXT(ID_DescentLabel, ShareControlPanel::OnMetricLabelChanged)
wxEND_EVENT_TABLE()

ShareControlPanel::ShareControlPanel(wxWindow* parent)
    : wxScrolled<wxPanel>(parent, wxID_ANY)
{
    SetBackgroundColour(wxColour(240, 240, 240)); // Light gray background

    // Enable vertical scrolling (10 pixels per scroll unit)
    SetScrollRate(0, FromDIP(10));

    // Create controls
    m_browseImageButton = new wxButton(this, ID_BrowseImage, "Browse Image...",
                                       wxDefaultPosition, FromDIP(wxSize(150, 30)));
    m_saveImageButton = new wxButton(this, ID_SaveImage, "Save Image...",
                                     wxDefaultPosition, FromDIP(wxSize(150, 30)));

    // Status labels
    m_imageStatusLabel = new wxStaticText(this, wxID_ANY, "No image loaded",
                                          wxDefaultPosition, FromDIP(wxSize(150, -1)));
    m_gpsStatusLabel = new wxStaticText(this, wxID_ANY, "No GPS track loaded",
                                        wxDefaultPosition, FromDIP(wxSize(150, -1)));

    // Create track control sliders
    m_scaleSlider = new wxSlider(this, ID_ScaleSlider, 80, 0, 100,
                                 wxDefaultPosition, FromDIP(wxSize(150, -1)),
                                 wxSL_HORIZONTAL | wxSL_LABELS);
    m_scaleValue = new wxStaticText(this, wxID_ANY, "80%");

    m_colorPicker = new wxColourPickerCtrl(this, ID_ColorPicker,
                                           wxColour(255, 255, 255), // White default
                                           wxDefaultPosition, FromDIP(wxSize(150, 30)));

    m_transparencySlider = new wxSlider(this, ID_TransparencySlider, 100, 0, 100,
                                        wxDefaultPosition, FromDIP(wxSize(150, -1)),
                                        wxSL_HORIZONTAL | wxSL_LABELS);
    m_transparencyValue = new wxStaticText(this, wxID_ANY, "100%");

    m_thicknessSlider = new wxSlider(this, ID_ThicknessSlider, 5, 1, 20,
                                     wxDefaultPosition, FromDIP(wxSize(150, -1)),
                                     wxSL_HORIZONTAL | wxSL_LABELS);
    m_thicknessValue = new wxStaticText(this, wxID_ANY, "5 px");

    // Create crop controls
    m_enableCropCheckbox = new wxCheckBox(this, ID_EnableCrop, "Enable Crop");
    m_cropOriginalRadio = new wxRadioButton(this, ID_CropOriginal, "Original",
                                            wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    m_cropSquareRadio = new wxRadioButton(this, ID_CropSquare, "Square");
    m_cropFreeRadio = new wxRadioButton(this, ID_CropFree, "Free");

    // Crop presets disabled by default
    m_cropOriginalRadio->Enable(false);
    m_cropSquareRadio->Enable(false);
    m_cropFreeRadio->Enable(false);

    // Default to Original preset
    m_cropOriginalRadio->SetValue(true);

    // Create metadata controls
    m_enableMetadataCheckbox = new wxCheckBox(this, ID_EnableMetadata, "Enable Metadata");
    m_layoutLeftRadio = new wxRadioButton(this, ID_LayoutLeft, "Left",
                                          wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    m_layoutRightRadio = new wxRadioButton(this, ID_LayoutRight, "Right");
    m_layoutBottomCenterRadio = new wxRadioButton(this, ID_LayoutBottomCenter, "Bottom Center");

    // Metadata layout presets disabled by default
    m_layoutLeftRadio->Enable(false);
    m_layoutRightRadio->Enable(false);
    m_layoutBottomCenterRadio->Enable(false);

    // Default to Left layout
    m_layoutLeftRadio->SetValue(true);

    // Font size slider (0.5-10% of image width in 0.5% steps, default 2.5%)
    // Slider uses integer values 1-20, representing 0.5%-10% (value * 0.5)
    m_metadataFontSizeSlider = new wxSlider(this, ID_MetadataFontSize, 5, 1, 20,
                                            wxDefaultPosition, FromDIP(wxSize(150, -1)),
                                            wxSL_HORIZONTAL | wxSL_LABELS);
    m_metadataFontSizeValue = new wxStaticText(this, wxID_ANY, "2.5%");

    // Color picker (default white)
    m_metadataColorPicker = new wxColourPickerCtrl(this, ID_MetadataColor,
                                                    wxColour(255, 255, 255),
                                                    wxDefaultPosition, FromDIP(wxSize(150, 30)));

    // Create metric controls
    m_distanceCheckbox = new wxCheckBox(this, ID_DistanceCheckbox, "Distance");
    m_distanceLabel = new wxTextCtrl(this, ID_DistanceLabel, "Distance",
                                     wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_distanceLabel->SetHint("Custom label");

    m_timeCheckbox = new wxCheckBox(this, ID_TimeCheckbox, "Time");
    m_timeLabel = new wxTextCtrl(this, ID_TimeLabel, "Time",
                                 wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_timeLabel->SetHint("Custom label");

    m_speedCheckbox = new wxCheckBox(this, ID_SpeedCheckbox, "Speed");
    m_speedLabel = new wxTextCtrl(this, ID_SpeedLabel, "Speed",
                                  wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_speedLabel->SetHint("Custom label");

    m_paceCheckbox = new wxCheckBox(this, ID_PaceCheckbox, "Pace");
    m_paceLabel = new wxTextCtrl(this, ID_PaceLabel, "Pace",
                                 wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_paceLabel->SetHint("Custom label");

    m_heartRateCheckbox = new wxCheckBox(this, ID_HeartRateCheckbox, "Heart Rate");
    m_heartRateLabel = new wxTextCtrl(this, ID_HeartRateLabel, "Heart Rate",
                                      wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_heartRateLabel->SetHint("Custom label");

    m_ascentCheckbox = new wxCheckBox(this, ID_AscentCheckbox, "Ascent");
    m_ascentLabel = new wxTextCtrl(this, ID_AscentLabel, "Ascent",
                                   wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_ascentLabel->SetHint("Custom label");

    m_descentCheckbox = new wxCheckBox(this, ID_DescentCheckbox, "Descent");
    m_descentLabel = new wxTextCtrl(this, ID_DescentLabel, "Descent",
                                    wxDefaultPosition, FromDIP(wxSize(120, -1)));
    m_descentLabel->SetHint("Custom label");

    // Layout
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);

    // Add title
    wxStaticText* title = new wxStaticText(this, wxID_ANY, "Controls",
                                           wxDefaultPosition, wxDefaultSize, wxALIGN_CENTER);
    wxFont titleFont = title->GetFont();
    titleFont.SetPointSize(titleFont.GetPointSize() + 2);
    titleFont.SetWeight(wxFONTWEIGHT_BOLD);
    title->SetFont(titleFont);

    mainSizer->Add(title, 0, wxALL | wxCENTER, FromDIP(10));
    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(10));

    // Image section
    wxStaticText* imageSection = new wxStaticText(this, wxID_ANY, "Image:");
    wxFont sectionFont = imageSection->GetFont();
    sectionFont.SetWeight(wxFONTWEIGHT_BOLD);
    imageSection->SetFont(sectionFont);

    mainSizer->Add(imageSection, 0, wxALL, FromDIP(10));
    mainSizer->Add(m_browseImageButton, 0, wxALL | wxEXPAND, FromDIP(10));
    mainSizer->Add(m_imageStatusLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // GPS section
    wxStaticText* gpsSection = new wxStaticText(this, wxID_ANY, "GPS Track:");
    gpsSection->SetFont(sectionFont);

    mainSizer->Add(gpsSection, 0, wxALL, FromDIP(10));
    mainSizer->Add(m_gpsStatusLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // Track controls section
    wxStaticText* controlsSection = new wxStaticText(this, wxID_ANY, "Track Settings:");
    controlsSection->SetFont(sectionFont);

    mainSizer->Add(controlsSection, 0, wxALL, FromDIP(10));

    // Scale control
    wxStaticText* scaleLabel = new wxStaticText(this, wxID_ANY, "Scale:");
    mainSizer->Add(scaleLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_scaleSlider, 0, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    mainSizer->Add(m_scaleValue, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Color control
    wxStaticText* colorLabel = new wxStaticText(this, wxID_ANY, "Color:");
    mainSizer->Add(colorLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_colorPicker, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Transparency control
    wxStaticText* transparencyLabel = new wxStaticText(this, wxID_ANY, "Transparency:");
    mainSizer->Add(transparencyLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_transparencySlider, 0, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    mainSizer->Add(m_transparencyValue, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Thickness control
    wxStaticText* thicknessLabel = new wxStaticText(this, wxID_ANY, "Line Thickness:");
    mainSizer->Add(thicknessLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_thicknessSlider, 0, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    mainSizer->Add(m_thicknessValue, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // Crop section
    wxStaticText* cropSection = new wxStaticText(this, wxID_ANY, "Crop:");
    cropSection->SetFont(sectionFont);

    mainSizer->Add(cropSection, 0, wxALL, FromDIP(10));
    mainSizer->Add(m_enableCropCheckbox, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Crop presets sub-section
    wxStaticText* presetsLabel = new wxStaticText(this, wxID_ANY, "Presets:");
    mainSizer->Add(presetsLabel, 0, wxLEFT | wxRIGHT, FromDIP(15));
    mainSizer->Add(m_cropOriginalRadio, 0, wxLEFT | wxRIGHT, FromDIP(20));
    mainSizer->Add(m_cropSquareRadio, 0, wxLEFT | wxRIGHT, FromDIP(20));
    mainSizer->Add(m_cropFreeRadio, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(20));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // Metadata section
    wxStaticText* metadataSection = new wxStaticText(this, wxID_ANY, "Metadata Overlay:");
    metadataSection->SetFont(sectionFont);

    mainSizer->Add(metadataSection, 0, wxALL, FromDIP(10));
    mainSizer->Add(m_enableMetadataCheckbox, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Layout presets sub-section
    wxStaticText* layoutLabel = new wxStaticText(this, wxID_ANY, "Layout:");
    mainSizer->Add(layoutLabel, 0, wxLEFT | wxRIGHT, FromDIP(15));
    mainSizer->Add(m_layoutLeftRadio, 0, wxLEFT | wxRIGHT, FromDIP(20));
    mainSizer->Add(m_layoutRightRadio, 0, wxLEFT | wxRIGHT, FromDIP(20));
    mainSizer->Add(m_layoutBottomCenterRadio, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(20));

    // Font size control
    wxStaticText* fontSizeLabel = new wxStaticText(this, wxID_ANY, "Font Size:");
    mainSizer->Add(fontSizeLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_metadataFontSizeSlider, 0, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    mainSizer->Add(m_metadataFontSizeValue, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Color control
    wxStaticText* metadataColorLabel = new wxStaticText(this, wxID_ANY, "Text Color:");
    mainSizer->Add(metadataColorLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_metadataColorPicker, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // Metrics section
    wxStaticText* metricsSection = new wxStaticText(this, wxID_ANY, "Metrics:");
    metricsSection->SetFont(sectionFont);

    mainSizer->Add(metricsSection, 0, wxALL, FromDIP(10));

    // Distance metric
    mainSizer->Add(m_distanceCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_distanceLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Time metric
    mainSizer->Add(m_timeCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_timeLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Speed metric
    mainSizer->Add(m_speedCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_speedLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Pace metric
    mainSizer->Add(m_paceCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_paceLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Heart Rate metric
    mainSizer->Add(m_heartRateCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_heartRateLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Ascent metric
    mainSizer->Add(m_ascentCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_ascentLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    // Descent metric
    mainSizer->Add(m_descentCheckbox, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(10));
    mainSizer->Add(m_descentLabel, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    mainSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));

    // Save section
    wxStaticText* saveSection = new wxStaticText(this, wxID_ANY, "Save:");
    saveSection->SetFont(sectionFont);

    mainSizer->Add(saveSection, 0, wxALL, FromDIP(10));
    mainSizer->Add(m_saveImageButton, 0, wxALL | wxEXPAND, FromDIP(10));

    SetSizer(mainSizer);
    SetMinSize(FromDIP(wxSize(200, 400)));

    // Load saved custom labels from settings
    wxConfig config("GarminFitUtilities");
    wxString savedDistanceLabel = config.Read("/Share/DistanceLabel", "Distance");
    wxString savedTimeLabel = config.Read("/Share/TimeLabel", "Time");
    wxString savedSpeedLabel = config.Read("/Share/SpeedLabel", "Speed");
    wxString savedPaceLabel = config.Read("/Share/PaceLabel", "Pace");
    wxString savedHeartRateLabel = config.Read("/Share/HeartRateLabel", "Heart Rate");
    wxString savedAscentLabel = config.Read("/Share/AscentLabel", "Ascent");
    wxString savedDescentLabel = config.Read("/Share/DescentLabel", "Descent");
    m_distanceLabel->SetValue(savedDistanceLabel);
    m_timeLabel->SetValue(savedTimeLabel);
    m_speedLabel->SetValue(savedSpeedLabel);
    m_paceLabel->SetValue(savedPaceLabel);
    m_heartRateLabel->SetValue(savedHeartRateLabel);
    m_ascentLabel->SetValue(savedAscentLabel);
    m_descentLabel->SetValue(savedDescentLabel);

    // Configure scrolling - adjust window size to fit content
    FitInside();
}

double ShareControlPanel::GetTrackScale() const
{
    return m_scaleSlider->GetValue() / 100.0;
}

wxColour ShareControlPanel::GetTrackColor() const
{
    return m_colorPicker->GetColour();
}

double ShareControlPanel::GetTrackTransparency() const
{
    return m_transparencySlider->GetValue() / 100.0;
}

int ShareControlPanel::GetTrackThickness() const
{
    return m_thicknessSlider->GetValue(); // Pixels at original resolution
}

void ShareControlPanel::SetImageStatus(const wxString& status)
{
    m_imageStatusLabel->SetLabel(status);
}

void ShareControlPanel::SetGPSStatus(const wxString& status)
{
    m_gpsStatusLabel->SetLabel(status);
}

void ShareControlPanel::OnBrowseImage(wxCommandEvent& WXUNUSED(event))
{
    if (m_browseImageCallback) {
        m_browseImageCallback();
    }
}

void ShareControlPanel::OnSaveImage(wxCommandEvent& WXUNUSED(event))
{
    if (m_saveImageCallback) {
        m_saveImageCallback();
    }
}

void ShareControlPanel::OnScaleChanged(wxCommandEvent& WXUNUSED(event))
{
    int value = m_scaleSlider->GetValue();
    m_scaleValue->SetLabel(wxString::Format("%d%%", value));
    if (m_trackSettingsChangedCallback) {
        m_trackSettingsChangedCallback();
    }
}

void ShareControlPanel::OnColorChanged(wxColourPickerEvent& WXUNUSED(event))
{
    if (m_trackSettingsChangedCallback) {
        m_trackSettingsChangedCallback();
    }
}

void ShareControlPanel::OnTransparencyChanged(wxCommandEvent& WXUNUSED(event))
{
    int value = m_transparencySlider->GetValue();
    m_transparencyValue->SetLabel(wxString::Format("%d%%", value));
    if (m_trackSettingsChangedCallback) {
        m_trackSettingsChangedCallback();
    }
}

void ShareControlPanel::OnThicknessChanged(wxCommandEvent& WXUNUSED(event))
{
    int value = m_thicknessSlider->GetValue();
    m_thicknessValue->SetLabel(wxString::Format("%d px", value));
    if (m_trackSettingsChangedCallback) {
        m_trackSettingsChangedCallback();
    }
}

void ShareControlPanel::OnCropEnable(wxCommandEvent& event)
{
    bool enabled = event.IsChecked();

    // Enable/disable preset radio buttons
    m_cropOriginalRadio->Enable(enabled);
    m_cropSquareRadio->Enable(enabled);
    m_cropFreeRadio->Enable(enabled);

    if (m_cropSettingsChangedCallback) {
        m_cropSettingsChangedCallback();
    }
}

void ShareControlPanel::OnCropPresetChanged(wxCommandEvent& WXUNUSED(event))
{
    if (m_cropSettingsChangedCallback) {
        m_cropSettingsChangedCallback();
    }
}

bool ShareControlPanel::IsCropEnabled() const
{
    return m_enableCropCheckbox->GetValue();
}

ShareControlPanel::CropPreset ShareControlPanel::GetCropPreset() const
{
    if (m_cropSquareRadio->GetValue()) {
        return CROP_SQUARE;
    } else if (m_cropFreeRadio->GetValue()) {
        return CROP_FREE;
    } else {
        return CROP_ORIGINAL;
    }
}

void ShareControlPanel::OnMetadataEnable(wxCommandEvent& event)
{
    bool enabled = event.IsChecked();

    // Enable/disable layout radio buttons
    m_layoutLeftRadio->Enable(enabled);
    m_layoutRightRadio->Enable(enabled);
    m_layoutBottomCenterRadio->Enable(enabled);

    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

void ShareControlPanel::OnMetadataLayoutChanged(wxCommandEvent& WXUNUSED(event))
{
    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

void ShareControlPanel::OnMetadataFontSizeChanged(wxCommandEvent& WXUNUSED(event))
{
    int sliderValue = m_metadataFontSizeSlider->GetValue();
    double percentage = sliderValue * 0.5; // Convert 1-20 to 0.5%-10%
    m_metadataFontSizeValue->SetLabel(wxString::Format("%.1f%%", percentage));
    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

void ShareControlPanel::OnMetadataColorChanged(wxColourPickerEvent& WXUNUSED(event))
{
    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

bool ShareControlPanel::IsMetadataEnabled() const
{
    return m_enableMetadataCheckbox->GetValue();
}

ShareControlPanel::MetadataLayout ShareControlPanel::GetMetadataLayout() const
{
    if (m_layoutRightRadio->GetValue()) {
        return LAYOUT_RIGHT;
    } else if (m_layoutBottomCenterRadio->GetValue()) {
        return LAYOUT_BOTTOM_CENTER;
    } else {
        return LAYOUT_LEFT;
    }
}

double ShareControlPanel::GetMetadataFontSize() const
{
    int sliderValue = m_metadataFontSizeSlider->GetValue();
    return sliderValue * 0.5; // Convert 1-20 to 0.5%-10%
}

wxColour ShareControlPanel::GetMetadataColor() const
{
    return m_metadataColorPicker->GetColour();
}

void ShareControlPanel::OnMetricChanged(wxCommandEvent& WXUNUSED(event))
{
    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

void ShareControlPanel::OnMetricLabelChanged(wxCommandEvent& WXUNUSED(event))
{
    // Save custom labels to settings
    wxConfig config("GarminFitUtilities");
    config.Write("/Share/DistanceLabel", m_distanceLabel->GetValue());
    config.Write("/Share/TimeLabel", m_timeLabel->GetValue());
    config.Write("/Share/SpeedLabel", m_speedLabel->GetValue());
    config.Write("/Share/PaceLabel", m_paceLabel->GetValue());
    config.Write("/Share/HeartRateLabel", m_heartRateLabel->GetValue());
    config.Write("/Share/AscentLabel", m_ascentLabel->GetValue());
    config.Write("/Share/DescentLabel", m_descentLabel->GetValue());
    config.Flush();  // Ensure settings are written immediately

    if (m_metadataSettingsChangedCallback) {
        m_metadataSettingsChangedCallback();
    }
}

bool ShareControlPanel::IsDistanceEnabled() const
{
    return m_distanceCheckbox->GetValue();
}

bool ShareControlPanel::IsTimeEnabled() const
{
    return m_timeCheckbox->GetValue();
}

wxString ShareControlPanel::GetDistanceLabel() const
{
    wxString label = m_distanceLabel->GetValue().Trim();
    return label.IsEmpty() ? "Distance" : label;
}

wxString ShareControlPanel::GetTimeLabel() const
{
    wxString label = m_timeLabel->GetValue().Trim();
    return label.IsEmpty() ? "Time" : label;
}

bool ShareControlPanel::IsSpeedEnabled() const
{
    return m_speedCheckbox->GetValue();
}

bool ShareControlPanel::IsPaceEnabled() const
{
    return m_paceCheckbox->GetValue();
}

bool ShareControlPanel::IsHeartRateEnabled() const
{
    return m_heartRateCheckbox->GetValue();
}

wxString ShareControlPanel::GetSpeedLabel() const
{
    wxString label = m_speedLabel->GetValue().Trim();
    return label.IsEmpty() ? "Speed" : label;
}

wxString ShareControlPanel::GetPaceLabel() const
{
    wxString label = m_paceLabel->GetValue().Trim();
    return label.IsEmpty() ? "Pace" : label;
}

wxString ShareControlPanel::GetHeartRateLabel() const
{
    wxString label = m_heartRateLabel->GetValue().Trim();
    return label.IsEmpty() ? "Heart Rate" : label;
}

bool ShareControlPanel::IsAscentEnabled() const
{
    return m_ascentCheckbox->GetValue();
}

bool ShareControlPanel::IsDescentEnabled() const
{
    return m_descentCheckbox->GetValue();
}

wxString ShareControlPanel::GetAscentLabel() const
{
    wxString label = m_ascentLabel->GetValue().Trim();
    return label.IsEmpty() ? "Ascent" : label;
}

wxString ShareControlPanel::GetDescentLabel() const
{
    wxString label = m_descentLabel->GetValue().Trim();
    return label.IsEmpty() ? "Descent" : label;
}
