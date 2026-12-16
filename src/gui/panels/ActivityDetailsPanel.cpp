#include "ActivityDetailsPanel.hpp"
#include "../../metadata/fit_profile_ext.hpp"
#include "FitArchive.hpp"
#include "parsers/binary-mapper.hpp"
#include "parsers/gpx-export-scanner.hpp"
#include "writers/gpx-writer.hpp"
#include "utils/SettingsManager.hpp"
#include "utils/FileDialogHelper.hpp"
#include "utils/GuiUtils.hpp"
#include "utils/ActivityRenamer.hpp"
#include "utils/DataDirectoryResolver.hpp"
#include "utils/MetadataCache.hpp"
#include <cmath>
#include <iostream>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbox.h>
#include <wx/statline.h>
#include <wx/button.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <fit.hpp>
#include <fit_profile.hpp>

ActivityDetailsPanel::ActivityDetailsPanel(wxWindow* parent)
    : wxScrolledWindow(parent, wxID_ANY),
      m_activityNameText(nullptr),
      m_dateFileText(nullptr),
      m_iconFontLoaded(false),
      m_column1Sizer(nullptr),
      m_column2Sizer(nullptr),
      m_column3Sizer(nullptr),
      m_column4Sizer(nullptr),
      m_column1EmptyLabel(nullptr),
      m_column2EmptyLabel(nullptr),
      m_column3EmptyLabel(nullptr),
      m_column4EmptyLabel(nullptr),
      m_mainSizer(nullptr),
      m_contentSizer(nullptr),
      m_columnsSizer(nullptr),
      m_noSelectionText(nullptr),
      m_hasSelection(false),
      m_graphControlPanel(nullptr),
      m_graphsContainer(nullptr),
      m_hrGraph(nullptr),
      m_speedGraph(nullptr),
      m_elevationGraph(nullptr),
      m_temperatureGraph(nullptr),
      m_cadenceGraph(nullptr) {

    // Load icon font
    wxString fontPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!fontPath.IsEmpty() && wxFileExists(fontPath)) {
        if (wxFont::AddPrivateFont(fontPath)) {
            m_iconFont = wxFont(wxFontInfo(24).FaceName("connect-icons"));  // +5 size
            m_iconFontLoaded = m_iconFont.IsOk();
        }
    }

    SetScrollRate(10, 10);
    CreateLayout();
    ClearSelection();
}

void ActivityDetailsPanel::CreateLayout() {
    m_mainSizer = new wxBoxSizer(wxVERTICAL);

    // Create content sizer (will be hidden when no selection)
    m_contentSizer = new wxBoxSizer(wxVERTICAL);

    CreateHeaderSection();

    // Action buttons row
    wxBoxSizer* buttonSizer = new wxBoxSizer(wxHORIZONTAL);
    m_exportGpxButton = new wxButton(this, ID_EXPORT_GPX, "Export to GPX");
    m_exportGpxButton->SetMinSize(FromDIP(wxSize(120, 28)));
    m_exportGpxButton->Bind(wxEVT_BUTTON, &ActivityDetailsPanel::OnExportGPX, this);
    buttonSizer->Add(m_exportGpxButton, 0, wxRIGHT, FromDIP(5));
    buttonSizer->AddStretchSpacer();
    m_contentSizer->Add(buttonSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));

    CreateColumnsSection();
    CreateChartsSection();

    m_mainSizer->Add(m_contentSizer, 1, wxEXPAND | wxALL, 10);

    SetSizer(m_mainSizer);
}

void ActivityDetailsPanel::CreateHeaderSection() {
    // Activity Name (bigger font, clickable for renaming)
    m_activityNameText = new wxStaticText(this, wxID_ANY, "");
    wxFont nameFont = m_activityNameText->GetFont();
    nameFont.SetPointSize(nameFont.GetPointSize() + 4);
    nameFont.SetWeight(wxFONTWEIGHT_BOLD);
    m_activityNameText->SetFont(nameFont);

    // Bind double-click event for renaming
    m_activityNameText->Bind(wxEVT_LEFT_DCLICK, &ActivityDetailsPanel::OnActivityNameDoubleClick, this);

    // Date | File Name | User (with icon font for icon, normal for text)
    m_dateFileText = new SportHeaderText(this, wxID_ANY, m_iconFont);
    if (m_iconFontLoaded) {
        m_dateFileText->SetIconFont(m_iconFont);
    }

    m_contentSizer->Add(m_activityNameText, 0, wxALL, 10);
    m_contentSizer->Add(m_dateFileText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // Separator line
    m_contentSizer->Add(new wxStaticLine(this), 0, wxEXPAND | wxLEFT | wxRIGHT, 10);
}

void ActivityDetailsPanel::CreateColumnsSection() {
    // 4-column layout
    m_columnsSizer = new wxBoxSizer(wxHORIZONTAL);

    // Column 1: Activity (dynamic - will be built based on activity type)
    wxStaticBoxSizer* col1Box = new wxStaticBoxSizer(wxVERTICAL, this, "Activity");
    m_col1Box = col1Box;
    m_column1Sizer = new wxBoxSizer(wxVERTICAL);
    // Content will be added dynamically in RebuildColumn1()

    // Empty label will be created dynamically if needed
    m_column1EmptyLabel = nullptr;

    col1Box->Add(m_column1Sizer, 0, wxALL | wxEXPAND, 5);
    col1Box->SetMinSize(FromDIP(wxSize(200, -1))); // Set minimum width
    m_columnsSizer->Add(col1Box, 1, wxALL | wxALIGN_TOP, 5);

    // Column 2: Training Details
    wxStaticBoxSizer* col2Box = new wxStaticBoxSizer(wxVERTICAL, this, "Training Details");
    m_col2Box = col2Box;
    m_column2Sizer = new wxBoxSizer(wxVERTICAL);

    m_aerobicTERow = AddMetricRow(m_column2Sizer, "Aerobic TE:");
    m_anaerobicTERow = AddMetricRow(m_column2Sizer, "Anaerobic TE:");
    m_exerciseLoadRow = AddMetricRow(m_column2Sizer, "Exercise Load:");
    m_avgHeartRateRow = AddMetricRow(m_column2Sizer, "Average Heart Rate:");
    m_maxHeartRateRow = AddMetricRow(m_column2Sizer, "Maximum Heart Rate:");
    m_totalTimeRow = AddMetricRow(m_column2Sizer, "Total Time:");
    m_workoutTimeRow = AddMetricRow(m_column2Sizer, "Workout Time:");
    m_totalCaloriesRow = AddMetricRow(m_column2Sizer, "Total Calories:");
    m_activeCaloriesRow = AddMetricRow(m_column2Sizer, "Active Calories:");
    m_totalMetRow = AddMetricRow(m_column2Sizer, "MET:");
    m_avgRespirationRow = AddMetricRow(m_column2Sizer, "Avg Respiration:");

    // Empty label will be created dynamically if needed
    m_column2EmptyLabel = nullptr;

    col2Box->Add(m_column2Sizer, 0, wxALL | wxEXPAND, 5);
    col2Box->SetMinSize(FromDIP(wxSize(200, -1))); // Set minimum width
    m_columnsSizer->Add(col2Box, 1, wxALL | wxALIGN_TOP, 5);

    // Column 3: Other Metrics
    wxStaticBoxSizer* col3Box = new wxStaticBoxSizer(wxVERTICAL, this, "Other Metrics");
    m_col3Box = col3Box;
    m_column3Sizer = new wxBoxSizer(wxVERTICAL);

    m_avgTemperatureRow = AddMetricRow(m_column3Sizer, "Average Temperature:");
    m_sweatLossRow = AddMetricRow(m_column3Sizer, "Sweat Loss:");

    // Empty label will be created dynamically if needed
    m_column3EmptyLabel = nullptr;

    col3Box->Add(m_column3Sizer, 0, wxALL | wxEXPAND, 5);
    col3Box->SetMinSize(FromDIP(wxSize(200, -1))); // Set minimum width
    m_columnsSizer->Add(col3Box, 1, wxALL | wxALIGN_TOP, 5);

    // Column 4: Devices
    wxStaticBoxSizer* col4Box = new wxStaticBoxSizer(wxVERTICAL, this, "Devices");
    m_column4Sizer = new wxBoxSizer(wxVERTICAL);

    // Activity Created By
    wxStaticText* createdByLabel = new wxStaticText(this, wxID_ANY, "Activity Created By:");
    wxFont boldFont = createdByLabel->GetFont();
    boldFont.SetWeight(wxFONTWEIGHT_BOLD);
    createdByLabel->SetFont(boldFont);
    m_column4Sizer->Add(createdByLabel, 0, wxBOTTOM, 5);

    m_productRow = AddMetricRow(m_column4Sizer, "  Product:");
    m_serialNumberRow = AddMetricRow(m_column4Sizer, "  Serial:");
    m_batteryRow = AddMetricRow(m_column4Sizer, "  Battery:");
    m_column4Sizer->AddSpacer(10);

    // Sensors (will be populated dynamically based on activity data)

    // Empty label will be created dynamically if needed
    m_column4EmptyLabel = nullptr;

    col4Box->Add(m_column4Sizer, 0, wxALL | wxEXPAND, 5);
    col4Box->SetMinSize(FromDIP(wxSize(200, -1))); // Set minimum width
    m_columnsSizer->Add(col4Box, 1, wxALL | wxALIGN_TOP, 5);

    m_contentSizer->Add(m_columnsSizer, 0, wxEXPAND | wxALL, 10);
}

void ActivityDetailsPanel::CreateChartsSection() {
    // Control panel
    m_graphControlPanel = new GraphControlPanel(this);
    m_graphControlPanel->Bind(EVT_GRAPH_VISIBILITY_CHANGED,
                               &ActivityDetailsPanel::OnGraphVisibilityChanged, this);
    m_graphControlPanel->Bind(EVT_DISPLAY_MODE_CHANGED,
                               &ActivityDetailsPanel::OnDisplayModeChanged, this);
    m_graphControlPanel->Bind(EVT_STATISTICS_DISPLAY_CHANGED,
                               &ActivityDetailsPanel::OnStatisticsDisplayChanged, this);
    m_contentSizer->Add(m_graphControlPanel, 0, wxEXPAND | wxALL, FromDIP(10));

    // Container for graphs (stacked vertically)
    m_graphsContainer = new wxPanel(this);
    wxBoxSizer* graphsSizer = new wxBoxSizer(wxVERTICAL);

    // Create all graph panels
    m_hrGraph = new HeartRateGraphPanel(m_graphsContainer);
    m_speedGraph = new SpeedGraphPanel(m_graphsContainer);
    m_elevationGraph = new ElevationGraphPanel(m_graphsContainer);
    m_temperatureGraph = new TemperatureGraphPanel(m_graphsContainer);
    m_cadenceGraph = new CadenceGraphPanel(m_graphsContainer);
    // Health Snapshot graphs (colors as in mockups/README.md)
    m_spo2Graph = new MetricGraphPanel(m_graphsContainer, "Pulse Ox", "%", wxColour(11, 143, 232),
        [](const darauble::RecordPoint& p) { return p.spo2; });
    m_stressGraph = new MetricGraphPanel(m_graphsContainer, "Stress", "0-100", wxColour(247, 107, 21),
        [](const darauble::RecordPoint& p) { return p.stress; });
    m_respirationGraph = new MetricGraphPanel(m_graphsContainer, "Respiration", "brpm", wxColour(18, 165, 148),
        [](const darauble::RecordPoint& p) { return p.respiration; }, "%.1f");

    // Set minimum heights (300px each for better visibility)
    m_hrGraph->SetMinSize(FromDIP(wxSize(-1, 300)));
    m_speedGraph->SetMinSize(FromDIP(wxSize(-1, 300)));
    m_elevationGraph->SetMinSize(FromDIP(wxSize(-1, 300)));
    m_temperatureGraph->SetMinSize(FromDIP(wxSize(-1, 300)));
    m_cadenceGraph->SetMinSize(FromDIP(wxSize(-1, 300)));
    m_spo2Graph->SetMinSize(FromDIP(wxSize(-1, 250)));
    m_stressGraph->SetMinSize(FromDIP(wxSize(-1, 250)));
    m_respirationGraph->SetMinSize(FromDIP(wxSize(-1, 250)));

    graphsSizer->Add(m_hrGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_spo2Graph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_stressGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_respirationGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_speedGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_elevationGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_temperatureGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));
    graphsSizer->Add(m_cadenceGraph, 0, wxEXPAND | wxBOTTOM, FromDIP(10));

    m_graphsContainer->SetSizer(graphsSizer);
    m_contentSizer->Add(m_graphsContainer, 0, wxEXPAND | wxALL, FromDIP(10));

    // Initially hide all graphs
    m_hrGraph->Hide();
    m_speedGraph->Hide();
    m_elevationGraph->Hide();
    m_temperatureGraph->Hide();
    m_cadenceGraph->Hide();
    m_spo2Graph->Hide();
    m_stressGraph->Hide();
    m_respirationGraph->Hide();
}

ActivityDetailsPanel::MetricRow ActivityDetailsPanel::AddMetricRow(wxSizer* sizer, const wxString& label, const wxString& initialValue) {
    wxBoxSizer* rowSizer = new wxBoxSizer(wxHORIZONTAL);

    wxStaticText* labelText = new wxStaticText(this, wxID_ANY, label,
                                                wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);
    wxFont labelFont = labelText->GetFont();
    labelFont.SetWeight(wxFONTWEIGHT_BOLD);
    labelText->SetFont(labelFont);

    wxStaticText* valueText = new wxStaticText(this, wxID_ANY, initialValue,
                                                wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);

    // Don't let label wrap, expand value area
    rowSizer->Add(labelText, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, 5);
    rowSizer->Add(valueText, 1, wxEXPAND | wxALIGN_CENTER_VERTICAL);

    sizer->Add(rowSizer, 0, wxEXPAND | wxBOTTOM, 3);

    MetricRow row;
    row.rowSizer = rowSizer;
    row.valueWidget = valueText;
    row.parentSizer = sizer;
    return row;
}

void ActivityDetailsPanel::SetMetricRowValue(MetricRow& row, const wxString& value) {
    // Update the value
    row.valueWidget->SetLabel(value);

    // Show or hide the entire row via parent sizer based on whether value is "--"
    if (value == "--") {
        row.parentSizer->Show(row.rowSizer, false);
        row.parentSizer->Layout();  // Apply the visibility change immediately
    } else {
        row.parentSizer->Show(row.rowSizer, true);
        row.parentSizer->Layout();  // Apply the visibility change immediately
    }
}

wxStaticText* ActivityDetailsPanel::CreateEmptyLabel() {
    wxStaticText* label = new wxStaticText(this, wxID_ANY, "No values to display");
    wxFont font = label->GetFont();
    font.SetStyle(wxFONTSTYLE_ITALIC);
    label->SetFont(font);
    label->SetForegroundColour(wxColour(128, 128, 128));
    return label;
}

void ActivityDetailsPanel::UpdateColumnVisibility(wxBoxSizer* columnSizer, wxStaticText*& emptyLabel) {
    // Count visible rows in the column (excluding the empty label itself)
    int visibleRows = 0;
    wxSizerItemList& items = columnSizer->GetChildren();

    for (wxSizerItem* item : items) {
        if (!item->IsShown()) {
            continue;
        }

        wxWindow* window = item->GetWindow();
        if (window && window != emptyLabel) {
            visibleRows++;
        }

        // For sizers (MetricRow containers), check if they have visible children
        wxSizer* sizer = item->GetSizer();
        if (sizer) {
            bool hasVisibleChildren = false;
            wxSizerItemList& sizerItems = sizer->GetChildren();
            for (wxSizerItem* sizerItem : sizerItems) {
                if (sizerItem->IsShown()) {
                    hasVisibleChildren = true;
                    break;
                }
            }
            if (hasVisibleChildren) {
                visibleRows++;
            }
        }
    }

    // Add empty label ONLY if there are no visible rows
    if (visibleRows == 0) {
        if (!emptyLabel) {
            emptyLabel = CreateEmptyLabel();
            columnSizer->Add(emptyLabel, 0, wxALL, 5);
            columnSizer->Layout();  // Apply the change immediately
        }
    } else {
        // Remove empty label if it exists
        if (emptyLabel) {
            columnSizer->Detach(emptyLabel);
            emptyLabel->Destroy();
            emptyLabel = nullptr;
            columnSizer->Layout();  // Apply the change immediately
        }
    }
}
void ActivityDetailsPanel::ClearSelection() {
    m_hasSelection = false;
    m_currentFilePath.clear();

    // Clear graph data
    if (m_hrGraph) {
        m_hrGraph->ClearData();
    }
    if (m_speedGraph) {
        m_speedGraph->ClearData();
    }
    if (m_elevationGraph) {
        m_elevationGraph->ClearData();
    }
    if (m_temperatureGraph) {
        m_temperatureGraph->ClearData();
    }
    if (m_cadenceGraph) {
        m_cadenceGraph->ClearData();
    }
    for (MetricGraphPanel* g : {m_spo2Graph, m_stressGraph, m_respirationGraph}) {
        if (g) g->ClearData();
    }

    // Hide the content
    m_contentSizer->ShowItems(false);

    // Create "no selection" message if it doesn't exist
    if (!m_noSelectionText) {
        m_noSelectionText = new wxStaticText(this, wxID_ANY, "No workout selected");
        wxFont font = m_noSelectionText->GetFont();
        font.SetPointSize(font.GetPointSize() + 2);
        font.SetStyle(wxFONTSTYLE_ITALIC);
        m_noSelectionText->SetFont(font);
        m_noSelectionText->SetForegroundColour(wxColour(128, 128, 128));

        m_mainSizer->Add(m_noSelectionText, 1, wxALL | wxALIGN_CENTER, 20);
    } else {
        // Show the existing "no selection" message
        m_noSelectionText->Show();
    }

    Layout();
}

void ActivityDetailsPanel::OnTabActivated(const std::string& activityFilePath) {
    if (activityFilePath.empty()) {
        ClearSelection();
    } else {
        m_currentFilePath = activityFilePath;
        LoadActivity(activityFilePath);
    }
}

void ActivityDetailsPanel::OnTabDeactivated() {
    // Keep data cached - nothing to do on deactivation
}

void ActivityDetailsPanel::LoadActivity(const std::string& fitFilePath) {
    try {
        // Load session data from FIT file
        darauble::BinaryMapper mapper(fitFilePath);
        darauble::SessionScanner scanner(fitFilePath, mapper, darauble::SessionScanMode::DETAILS);
        scanner.scan();

        if (!scanner.hasData()) {
            ClearSelection();
            return;
        }

        m_activityData = scanner.getData();
        m_hasSelection = true;

        // Update metrics and header (UpdateMetricsFromSession handles BOTH)
        UpdateMetricsFromSession();

        // Load record data for graphs
        LoadRecordData(fitFilePath);

        // Show content
        m_contentSizer->ShowItems(true);
        if (m_noSelectionText) {
            m_noSelectionText->Hide();
        }
        m_mainSizer->Layout();
        FitInside();  // Update scroll size for graphs
    } catch (const std::exception& e) {
        wxLogError("Failed to load activity: %s", e.what());
        ClearSelection();
    }
}

void ActivityDetailsPanel::LoadSessionData(const std::string& fitFilePath) {
    try {
        darauble::BinaryMapper mapper(fitFilePath);
        darauble::SessionScanner scanner(fitFilePath, mapper, darauble::SessionScanMode::DETAILS);
        scanner.scan();

        if (scanner.hasData()) {
            m_activityData = scanner.getData();
            UpdateMetricsFromSession();
        }
    } catch (const std::exception& e) {
        wxLogError("Failed to load session data: %s", e.what());
    }
}

void ActivityDetailsPanel::LoadRecordData(const std::string& fitFilePath) {
    try {
        darauble::BinaryMapper mapper(fitFilePath);
        darauble::RecordDataScanner scanner(mapper);
        scanner.scan();

        if (scanner.hasData()) {
            m_recordData = scanner.getData();

            // Set sport for speed/pace graph
            if (m_speedGraph) {
                m_speedGraph->SetSport(m_sessionData.sport, m_sessionData.subSport);
            }

            // Set data to all graphs
            if (m_hrGraph) {
                m_hrGraph->SetData(&m_recordData);
                ApplyHRZonesToGraph();
            }
            if (m_speedGraph) {
                m_speedGraph->SetData(&m_recordData);
            }
            if (m_elevationGraph) {
                m_elevationGraph->SetData(&m_recordData);
            }
            if (m_temperatureGraph) {
                m_temperatureGraph->SetData(&m_recordData);
            }
            if (m_cadenceGraph) {
                m_cadenceGraph->SetData(&m_recordData);
            }
            for (MetricGraphPanel* g : {m_spo2Graph, m_stressGraph, m_respirationGraph}) {
                if (g) g->SetData(&m_recordData);
            }

            // Update visibility based on control panel
            UpdateGraphsDisplay();
        }
    } catch (const std::exception& e) {
        wxLogError("Failed to load record data: %s", e.what());
    }
}

void ActivityDetailsPanel::ApplyHRZonesToGraph() {
    if (!m_hrGraph) {
        return;
    }

    SettingsManager& settings = SettingsManager::Instance();

    int t1 = settings.GetInt("hr_zone_threshold_1", 0);
    int t2 = settings.GetInt("hr_zone_threshold_2", 0);
    int t3 = settings.GetInt("hr_zone_threshold_3", 0);
    int t4 = settings.GetInt("hr_zone_threshold_4", 0);

    // Only apply zones if all thresholds are configured properly
    if (t1 > 0 && t2 > t1 && t3 > t2 && t4 > t3) {
        std::vector<HRZone> zones;
        zones.push_back({0, static_cast<uint8_t>(t1), wxColour(128, 128, 128), "Zone 1"});
        zones.push_back({static_cast<uint8_t>(t1), static_cast<uint8_t>(t2), wxColour(135, 206, 250), "Zone 2"});
        zones.push_back({static_cast<uint8_t>(t2), static_cast<uint8_t>(t3), wxColour(0, 255, 0), "Zone 3"});
        zones.push_back({static_cast<uint8_t>(t3), static_cast<uint8_t>(t4), wxColour(255, 165, 0), "Zone 4"});
        zones.push_back({static_cast<uint8_t>(t4), 255, wxColour(255, 0, 0), "Zone 5"});
        m_hrGraph->SetHRZones(zones);
    }
}

void ActivityDetailsPanel::UpdateMetricsFromSession() {
    // Freeze the window to prevent flickering and layout issues during rebuild
    Freeze();

    // Get aggregated session data and store it
    m_sessionData = m_activityData.getAggregatedData();

    // ========== POPULATE HEADER ==========
    // Load .meta file to get custom activity name and cached metadata
    // x.meta for x.fit and for x.fit.7z
    wxString metaPath = MetadataCache::GetMetaFilePath(wxString::FromUTF8(m_currentFilePath));

    ActivityDisplayData displayData;
    bool hasMetadata = false;

    if (wxFileExists(metaPath)) {
        hasMetadata = MetadataCache::LoadFromCache(wxString(m_currentFilePath), displayData);
    }

    if (hasMetadata) {
        // Use cached metadata from .meta file for custom name
        m_activityNameText->SetLabel(displayData.name.IsEmpty() ? "Unnamed Activity" : displayData.name);

        // Build header: sport icon + sport name + date + filename
        // Note: Use m_currentFilePath for filename since displayData.fullPath may be empty
        wxFileName fn(m_currentFilePath);
        wxString filename = fn.GetFullName();

        wxString sportDisplay = displayData.sportIcon.IsEmpty() ? displayData.sportName :
                                (displayData.sportIcon + " " + displayData.sportName);
        m_headerText = sportDisplay + "  |  " + displayData.date + "  |  " + filename;
    } else {
        // Fallback: Extract from filename if no .meta file
        wxFileName fn(m_currentFilePath);
        m_activityNameText->SetLabel(wxString::FromUTF8(darauble::core::FitStem(m_currentFilePath)));
        m_headerText = fn.GetFullName();
    }

    // Append user name to header if available
    if (!m_sessionData.userName.empty()) {
        wxString newHeader = m_headerText + "  |  " + wxString::FromUTF8(m_sessionData.userName);
        m_dateFileText->SetLabel(newHeader);
    } else {
        m_dateFileText->SetLabel(m_headerText);
    }

    LoadSnapshot();

    // Rebuild Column 1 based on activity category
    RebuildColumn1();

    // Update Column 1 values
    UpdateColumn1Values();

    // Column 2: Training Details
    // Note: For training effect and exercise load, 0.0 means no value (hide the row)
    SetMetricRowValue(m_aerobicTERow,
        (m_sessionData.totalTrainingEffect > 0.0) ? wxString::Format("%.1f", m_sessionData.totalTrainingEffect) : "--");
    SetMetricRowValue(m_anaerobicTERow,
        (m_sessionData.totalAnaerobicTrainingEffect > 0.0) ? wxString::Format("%.1f", m_sessionData.totalAnaerobicTrainingEffect) : "--");
    SetMetricRowValue(m_exerciseLoadRow,
        (m_sessionData.trainingLoadPeak > 0.0) ? wxString::Format("%.1f", m_sessionData.trainingLoadPeak) : "--");

    if (m_sessionData.avgHeartRate > 0) {
        SetMetricRowValue(m_avgHeartRateRow, wxString::Format("%d bpm", m_sessionData.avgHeartRate));
    } else {
        SetMetricRowValue(m_avgHeartRateRow, "--");
    }

    if (m_sessionData.maxHeartRate > 0) {
        SetMetricRowValue(m_maxHeartRateRow, wxString::Format("%d bpm", m_sessionData.maxHeartRate));
    } else {
        SetMetricRowValue(m_maxHeartRateRow, "--");
    }

    SetMetricRowValue(m_totalTimeRow, wxString::FromUTF8(m_sessionData.getFormattedDuration()));

    SetMetricRowValue(m_workoutTimeRow, wxString::FromUTF8(m_sessionData.getFormattedTimerTime()));

    if (m_sessionData.totalCalories > 0 && m_sessionData.totalCalories != FIT_UINT16_INVALID) {
        SetMetricRowValue(m_totalCaloriesRow, wxString::Format("%d kcal", m_sessionData.totalCalories));
    } else {
        SetMetricRowValue(m_totalCaloriesRow, "--");
    }

    int activeCalories = m_sessionData.getActiveCalories();
    SetMetricRowValue(m_activeCaloriesRow,
                      activeCalories >= 0 ? wxString::Format("%d kcal", activeCalories) : wxString("--"));

    // MET (Metabolic Equivalent of Task)
    if (m_sessionData.met > 0.0f) {
        SetMetricRowValue(m_totalMetRow, wxString::Format("%.1f", m_sessionData.met));
    } else {
        SetMetricRowValue(m_totalMetRow, "--");
    }

    if (m_sessionData.avgRespirationRate > 0) {
        SetMetricRowValue(m_avgRespirationRow, wxString::Format("%d brpm", m_sessionData.avgRespirationRate));
    } else {
        SetMetricRowValue(m_avgRespirationRow, "--");
    }

    // Column 3: Other Metrics
    if (m_sessionData.minTemperature != FIT_SINT8_INVALID) {
        if (m_sessionData.minTemperature != FIT_SINT8_INVALID && m_sessionData.maxTemperature != FIT_SINT8_INVALID) {
            // Show range if min and avg are different
            SetMetricRowValue(m_avgTemperatureRow, wxString::Format("%d°C (%d-%d°C)",
                m_sessionData.avgTemperature, m_sessionData.minTemperature, m_sessionData.maxTemperature));
        } else {
            SetMetricRowValue(m_avgTemperatureRow, wxString::Format("%d°C", m_sessionData.avgTemperature));
        }
    } else {
        SetMetricRowValue(m_avgTemperatureRow, "--");
    }

    // Sweat loss is not available in FIT files
    if (m_sessionData.sweatLoss > 0 && m_sessionData.sweatLoss != FIT_UINT16_INVALID) {
        SetMetricRowValue(m_sweatLossRow, wxString::Format("%d ml", m_sessionData.sweatLoss));
    } else {
        SetMetricRowValue(m_sweatLossRow, "--");
    }

    // Column 4: Product info
    if (m_activityData.productId != FIT_UINT16_INVALID) {
        // Use utility function to format product display
        SetMetricRowValue(m_productRow, GuiUtils::GetProductDisplayString(m_activityData.productId));
    } else {
        SetMetricRowValue(m_productRow, "--");
    }

    // Serial number
    if (m_activityData.serialNumber != FIT_UINT32Z_INVALID) {
        SetMetricRowValue(m_serialNumberRow, wxString::Format("%u", m_activityData.serialNumber));
    } else {
        SetMetricRowValue(m_serialNumberRow, "--");
    }

    // Battery level
    if (m_activityData.batteryStart != FIT_UINT8_INVALID && m_activityData.batteryEnd != FIT_UINT8_INVALID) {
        if (m_activityData.batteryStart == m_activityData.batteryEnd) {
            // Same battery level (no significant decline)
            SetMetricRowValue(m_batteryRow, wxString::Format("%u%%", m_activityData.batteryStart));
        } else {
            // Show battery decline
            SetMetricRowValue(m_batteryRow, wxString::Format("%u%% \u2192 %u%%", m_activityData.batteryStart, m_activityData.batteryEnd));
        }
    } else {
        SetMetricRowValue(m_batteryRow, "--");
    }

    // Update sensors display
    UpdateSensorsDisplay();

    ApplySnapshotLayout();

    // Update column visibility (show/hide empty labels)
    UpdateColumnVisibility(m_column1Sizer, m_column1EmptyLabel);
    UpdateColumnVisibility(m_column2Sizer, m_column2EmptyLabel);
    UpdateColumnVisibility(m_column3Sizer, m_column3EmptyLabel);
    UpdateColumnVisibility(m_column4Sizer, m_column4EmptyLabel);

    // NOW do the complete layout with CallAfter (this is the ONLY place with CallAfter)
    CallAfter([this]() {
        // First, reset all column minimum heights to auto
        for (size_t i = 0; i < m_columnsSizer->GetChildren().GetCount(); i++) {
            wxSizerItem* item = m_columnsSizer->GetItem(i);
            if (item && item->IsSizer()) {
                wxSizer* sizer = item->GetSizer();
                if (sizer) {
                    wxSize minSize = sizer->GetMinSize();
                    sizer->SetMinSize(FromDIP(wxSize(minSize.GetWidth(), -1)));  // -1 = auto height
                }
            }
        }

        m_contentSizer->Layout();
        m_columnsSizer->Layout();

        // Make all columns the same height as the tallest column
        int maxHeight = 0;
        for (size_t i = 0; i < m_columnsSizer->GetChildren().GetCount(); i++) {
            wxSizerItem* item = m_columnsSizer->GetItem(i);
            if (item) {
                wxSize size = item->GetSize();
                maxHeight = wxMax(maxHeight, size.GetHeight());
            }
        }

        // Set minimum height for all columns
        if (maxHeight > 0) {
            for (size_t i = 0; i < m_columnsSizer->GetChildren().GetCount(); i++) {
                wxSizerItem* item = m_columnsSizer->GetItem(i);
                if (item && item->IsSizer()) {
                    wxSizer* sizer = item->GetSizer();
                    if (sizer) {
                        wxSize minSize = sizer->GetMinSize();
                        sizer->SetMinSize(FromDIP(wxSize(minSize.GetWidth(), maxHeight)));
                    }
                }
            }
            m_columnsSizer->Layout();
        }

        FitInside();
        Thaw();
        SendSizeEvent(wxSEND_EVENT_POST);
    });
}

void ActivityDetailsPanel::LoadSnapshot() {
    m_isSnapshot = false;
    m_snapshot = darauble::HealthSnapshotData();
    if (m_activityData.primarySport != FIT_SPORT_HEALTH_SNAPSHOT) {
        return;
    }
    try {
        darauble::BinaryMapper mapper(m_currentFilePath);
        darauble::HealthSnapshotScanner scanner(mapper);
        scanner.scan();
        m_isSnapshot = scanner.isSnapshot();
        if (m_isSnapshot) {
            m_snapshot = scanner.getData();
        }
    } catch (const std::exception& e) {
        std::cout << "Health Snapshot scan failed: " << e.what() << std::endl;
    }
}

// A Health Snapshot uses the same boxes: column 1 holds the measurements, column 2
// only the times, column 3 is hidden, and there is nothing to export to GPX.
void ActivityDetailsPanel::ApplySnapshotLayout() {
    m_col1Box->GetStaticBox()->SetLabel(m_isSnapshot ? "Health Snapshot" : "Activity");
    m_col2Box->GetStaticBox()->SetLabel(m_isSnapshot ? "Measurement" : "Training Details");
    m_columnsSizer->Show(m_col3Box, !m_isSnapshot);
    m_exportGpxButton->Show(!m_isSnapshot);

    if (!m_isSnapshot) {
        return;
    }
    for (MetricRow* row : {&m_aerobicTERow, &m_anaerobicTERow, &m_exerciseLoadRow, &m_avgHeartRateRow,
                           &m_maxHeartRateRow, &m_totalCaloriesRow, &m_activeCaloriesRow, &m_totalMetRow,
                           &m_avgRespirationRow, &m_avgTemperatureRow, &m_sweatLossRow}) {
        SetMetricRowValue(*row, "--");
    }
}

ActivityCategory ActivityDetailsPanel::GetActivityCategory() const {
    if (m_isSnapshot) {
        return ActivityCategory::HEALTH_SNAPSHOT;
    }

    // SETS_BASED activities
    if (m_sessionData.sport == FIT_SPORT_TRAINING &&
        m_sessionData.subSport == FIT_SUB_SPORT_STRENGTH_TRAINING) {
        return ActivityCategory::SETS_BASED;
    }
    if (m_sessionData.sport == FIT_SPORT_HIIT
        || (m_sessionData.sport == FIT_SPORT_TRAINING && m_sessionData.subSport == FIT_SUB_SPORT_HIIT))
    {
        return ActivityCategory::SETS_BASED;
    }

    // POSE_MOVE_BASED activities
    if (m_sessionData.sport == FIT_SPORT_TRAINING &&
        (m_sessionData.subSport == FIT_SUB_SPORT_YOGA || m_sessionData.subSport == FIT_SUB_SPORT_PILATES)) {
        return ActivityCategory::POSE_MOVE_BASED;
    }
    if (m_sessionData.sport == FIT_SPORT_FITNESS_EQUIPMENT &&
        (m_sessionData.subSport == FIT_SUB_SPORT_YOGA || m_sessionData.subSport == FIT_SUB_SPORT_PILATES)) {
        return ActivityCategory::POSE_MOVE_BASED;
    }

    // DISTANCE_BASED activities
    if (m_sessionData.sport == FIT_SPORT_RUNNING ||
        m_sessionData.sport == FIT_SPORT_WALKING ||
        m_sessionData.sport == FIT_SPORT_HIKING ||
        m_sessionData.sport == FIT_SPORT_CYCLING ||
        m_sessionData.sport == FIT_SPORT_SWIMMING) {
        return ActivityCategory::DISTANCE_BASED;
    }

    return ActivityCategory::UNKNOWN;
}

void ActivityDetailsPanel::RebuildColumn1() {
    // Clear all existing metrics
    m_column1Sizer->Clear(true);  // true = delete all child windows and sizers

    m_column1Values.clear();
    m_column1Labels.clear();

    // Empty label will be created dynamically if needed
    m_column1EmptyLabel = nullptr;

    // Don't create any widgets here - they'll be created on-demand in UpdateColumn1Values()
    // when we have actual values to display
}

void ActivityDetailsPanel::AddColumn1Metric(const std::string& metricId, const wxString& label) {
    wxBoxSizer* rowSizer = new wxBoxSizer(wxHORIZONTAL);

    wxStaticText* labelText = new wxStaticText(this, wxID_ANY, label,
                                                wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);
    wxFont labelFont = labelText->GetFont();
    labelFont.SetWeight(wxFONTWEIGHT_BOLD);
    labelText->SetFont(labelFont);

    wxStaticText* valueText = new wxStaticText(this, wxID_ANY, "--",
                                                wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);

    rowSizer->Add(labelText, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, 5);
    rowSizer->Add(valueText, 1, wxEXPAND | wxALIGN_CENTER_VERTICAL);

    m_column1Sizer->Add(rowSizer, 0, wxEXPAND | wxBOTTOM, 3);

    // Store in maps
    m_column1Values[metricId] = valueText;
    m_column1Labels[metricId] = labelText;
}

void ActivityDetailsPanel::UpdateColumn1Values() {
    ActivityCategory category = GetActivityCategory();

    switch (category) {
        case ActivityCategory::DISTANCE_BASED:
            SetMetricValue("distance", "Distance:", wxString::FromUTF8(m_sessionData.getFormattedDistance()));
            SetMetricValue("impact_load", "Impact\u00A0Load:",
                (m_sessionData.impactLoad > 0.0) ? wxString::Format("%.2f km", m_sessionData.impactLoad) : "--");

            // Parse speed/pace
            {
                std::string speedPace = m_sessionData.getFormattedSpeed();
                if (speedPace.find(", ") != std::string::npos) {
                    size_t commaPos = speedPace.find(", ");
                    SetMetricValue("avg_speed", "Average\u00A0Speed:", wxString::FromUTF8(speedPace.substr(0, commaPos)));
                    SetMetricValue("avg_pace", "Average\u00A0Pace:", wxString::FromUTF8(speedPace.substr(commaPos + 2)));
                } else {
                    SetMetricValue("avg_speed", "Average\u00A0Speed:", wxString::FromUTF8(speedPace));
                    SetMetricValue("avg_pace", "Average\u00A0Pace:", "--");
                }
            }

            SetMetricValue("avg_cadence", "Average\u00A0Cadence:",
                (m_sessionData.avgCadence > 0) ? wxString::Format("%d spm", m_sessionData.avgCadence) : "--");

            if (m_sessionData.totalCycles > 0) {
                uint32_t value = m_sessionData.totalCycles;
                if (m_sessionData.sport == FIT_SPORT_RUNNING ||
                    m_sessionData.sport == FIT_SPORT_WALKING ||
                    m_sessionData.sport == FIT_SPORT_HIKING) {
                    value *= 2; // strides to steps
                }
                SetMetricValue("steps_rotations", "Steps\u00A0/\u00A0Rotations:", wxString::Format("%u", value));
            } else {
                SetMetricValue("steps_rotations", "Steps\u00A0/\u00A0Rotations:", "--");
            }

            SetMetricValue("total_ascent", "Total\u00A0Ascent:",
                (m_sessionData.totalAscent > 0) ? wxString::Format("%u m", m_sessionData.totalAscent) : "--");
            SetMetricValue("total_descent", "Total\u00A0Descent:",
                (m_sessionData.totalDescent > 0) ? wxString::Format("%u m", m_sessionData.totalDescent) : "--");
            SetMetricValue("laps", "Laps:",
                (m_sessionData.numLaps > 0) ? wxString::Format("%u", m_sessionData.numLaps) : "--");
            break;

        case ActivityCategory::SETS_BASED:
            SetMetricValue("total_reps", "Total\u00A0Reps:",
                (m_sessionData.totalCycles > 0) ? wxString::Format("%u", m_sessionData.totalCycles) : "--");
            SetMetricValue("total_sets", "Total\u00A0Sets:",
                (m_sessionData.totalSets > 0) ? wxString::Format("%u", m_sessionData.totalSets) : "--");
            break;

        case ActivityCategory::HEALTH_SNAPSHOT: {
            auto num = [](double v) {
                return std::fabs(v - std::round(v)) < 0.05 ? wxString::Format("%.0f", v) : wxString::Format("%.1f", v);
            };
            auto range = [&](const darauble::HealthSnapshotStat& st, const wxString& unit) -> wxString {
                if (std::isnan(st.min) || std::isnan(st.max)) return "--";
                return num(st.min) + "-" + num(st.max) + unit;
            };
            const auto& s = m_snapshot;
            SetMetricValue("hr_avg", "Average\u00A0Heart\u00A0Rate:", s.heartRate.valid() ? num(s.heartRate.avg) + " bpm" : "--");
            SetMetricValue("hr_range", "Heart\u00A0Rate\u00A0Range:", range(s.heartRate, " bpm"));
            SetMetricValue("rmssd", "HRV\u00A0(RMSSD):", std::isnan(s.rmssd) ? wxString("--") : num(s.rmssd) + " ms");
            SetMetricValue("sdrr", "HRV\u00A0(SDRR):", std::isnan(s.sdrr) ? wxString("--") : num(s.sdrr) + " ms");
            SetMetricValue("spo2_avg", "Pulse\u00A0Ox:", s.spo2.valid() ? num(s.spo2.avg) + " %" : "--");
            SetMetricValue("spo2_range", "Pulse\u00A0Ox\u00A0Range:", range(s.spo2, " %"));
            if (s.stress.valid()) {
                wxString level = wxString::FromUTF8(darauble::StressLevelName(s.stress.avg));
                SetMetricValue("stress_avg", "Stress:", num(s.stress.avg) + (level.IsEmpty() ? "" : " (" + level + ")"));
            }
            SetMetricValue("stress_range", "Stress\u00A0Range:", range(s.stress, ""));
            SetMetricValue("resp_avg", "Respiration:", s.respiration.valid() ? num(s.respiration.avg) + " brpm" : "--");
            SetMetricValue("resp_range", "Respiration\u00A0Range:", range(s.respiration, " brpm"));
            break;
        }

        case ActivityCategory::POSE_MOVE_BASED:
            SetMetricValue("moves_poses", "Moves\u00A0/\u00A0Poses:",
                (m_sessionData.numLaps > 0) ? wxString::Format("%u", m_sessionData.numLaps) : "--");
            break;

        case ActivityCategory::UNKNOWN:
        default:
            SetMetricValue("distance", "Distance:", wxString::FromUTF8(m_sessionData.getFormattedDistance()));
            {
                std::string speedPace = m_sessionData.getFormattedSpeed();
                if (speedPace.find(", ") != std::string::npos) {
                    size_t commaPos = speedPace.find(", ");
                    SetMetricValue("avg_speed", "Average\u00A0Speed:", wxString::FromUTF8(speedPace.substr(0, commaPos)));
                } else {
                    SetMetricValue("avg_speed", "Average\u00A0Speed:", wxString::FromUTF8(speedPace));
                }
            }
            break;
    }
}

void ActivityDetailsPanel::SetMetricValue(const std::string& metricId, const wxString& label, const wxString& value) {
    // Only create the metric if value is not "--"
    if (value == "--") {
        return;
    }

    // Create the metric row
    AddColumn1Metric(metricId, label);

    // Set its value
    auto it = m_column1Values.find(metricId);
    if (it != m_column1Values.end()) {
        it->second->SetLabel(value);
    }
}

void ActivityDetailsPanel::UpdateSensorsDisplay() {
    // Clear any existing sensor widgets immediately (not deferred like Destroy())
    for (wxWindow* widget : m_sensorWidgets) {
        m_column4Sizer->Detach(widget);
        widget->Hide();
        delete widget;
    }
    m_sensorWidgets.clear();

    // Add sensors section if we have any sensors with valid values
    if (!m_activityData.sensors.empty()) {
        // First, check if we have any sensors with valid battery values
        bool hasSensorsWithBattery = false;
        for (const auto& sensor : m_activityData.sensors) {
            std::string batteryDisplay = sensor.getBatteryDisplay();
            if (batteryDisplay != "--") {
                hasSensorsWithBattery = true;
                break;
            }
        }

        // Only add sensors section if at least one sensor has battery info
        if (hasSensorsWithBattery) {
            // Add "Sensors:" label
            wxStaticText* sensorsLabel = new wxStaticText(this, wxID_ANY, "Sensors:");
            wxFont boldFont = sensorsLabel->GetFont();
            boldFont.SetWeight(wxFONTWEIGHT_BOLD);
            sensorsLabel->SetFont(boldFont);
            m_column4Sizer->Add(sensorsLabel, 0, wxTOP | wxBOTTOM, 5);
            m_sensorWidgets.push_back(sensorsLabel);

            // Add each sensor with valid battery display
            for (const auto& sensor : m_activityData.sensors) {
                std::string batteryDisplay = sensor.getBatteryDisplay();
                if (batteryDisplay != "--") {
                    wxString sensorDisplay = wxString::FromUTF8("  " + sensor.name + ": " + batteryDisplay);
                    wxStaticText* sensorText = new wxStaticText(this, wxID_ANY, sensorDisplay);
                    m_column4Sizer->Add(sensorText, 0, wxBOTTOM, 3);
                    m_sensorWidgets.push_back(sensorText);
                }
            }
        }
    }
}

void ActivityDetailsPanel::OnActivityNameDoubleClick(wxMouseEvent& event) {
    // Only allow renaming if an activity is selected
    if (!m_hasSelection || m_currentFilePath.empty()) {
        return;
    }

    wxString currentName = m_activityNameText->GetLabel();
    wxString fitFilePath = wxString::FromUTF8(m_currentFilePath);

    // Use ActivityRenamer utility
    ActivityRenamer::RenameActivity(
        this,
        fitFilePath,
        currentName,
        [this](const wxString& newName) {
            // Update the activity name label
            m_activityNameText->SetLabel(newName.IsEmpty() ? "Unnamed Activity" : newName);
            Layout();
        }
    );
}

void ActivityDetailsPanel::OnExportGPX(wxCommandEvent& event) {
    if (!m_hasSelection || m_currentFilePath.empty()) {
        return;
    }

    // Generate default GPX filename from FIT filename
    wxString defaultGpxName = wxString::FromUTF8(darauble::core::FitStem(m_currentFilePath)) + ".gpx";

    // Show save dialog with folder memory
    wxString gpxPathWx = FileDialogHelper::GetSaveFile(
        this,
        "Export to GPX",
        defaultGpxName,
        "GPX files (*.gpx)|*.gpx",
        FileDialogType::GPX_EXPORT,
        DefaultDirType::FIT_FILE_DIR,
        wxString::FromUTF8(m_currentFilePath)  // Context for default directory
    );

    if (gpxPathWx.IsEmpty()) {
        return;  // User cancelled
    }

    std::string gpxPath = gpxPathWx.ToStdString();

    // Perform export
    try {
        darauble::BinaryMapper mapper(m_currentFilePath);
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
}

void ActivityDetailsPanel::UpdateGraphsDisplay() {
    if (!m_graphControlPanel) {
        return;
    }

    // Update visibility (only show if checkbox is checked AND graph has valid data)
    if (m_hrGraph) {
        bool shouldShow = m_graphControlPanel->IsGraphVisible(GRAPH_HEART_RATE) && m_hrGraph->HasValidData();
        m_hrGraph->Show(shouldShow);
    }
    if (m_speedGraph) {
        bool shouldShow = m_graphControlPanel->IsGraphVisible(GRAPH_SPEED) && m_speedGraph->HasValidData();
        m_speedGraph->Show(shouldShow);
    }
    if (m_elevationGraph) {
        bool shouldShow = m_graphControlPanel->IsGraphVisible(GRAPH_ELEVATION) && m_elevationGraph->HasValidData();
        m_elevationGraph->Show(shouldShow);
    }
    if (m_temperatureGraph) {
        bool shouldShow = m_graphControlPanel->IsGraphVisible(GRAPH_TEMPERATURE) && m_temperatureGraph->HasValidData();
        m_temperatureGraph->Show(shouldShow);
    }
    if (m_cadenceGraph) {
        bool shouldShow = m_graphControlPanel->IsGraphVisible(GRAPH_CADENCE) && m_cadenceGraph->HasValidData();
        m_cadenceGraph->Show(shouldShow);
    }
    // Health Snapshot graphs: only for a snapshot (other activities may record
    // respiration/stress too, but their view stays as it was).
    for (MetricGraphPanel* g : {m_spo2Graph, m_stressGraph, m_respirationGraph}) {
        if (g) g->Show(m_isSnapshot && g->HasValidData());
    }

    // Update display mode (Cadence is always line-only)
    GraphDisplayMode mode = m_graphControlPanel->IsFilledMode() ?
                            GraphDisplayMode::FILLED : GraphDisplayMode::LINE_ONLY;

    if (m_hrGraph) {
        m_hrGraph->SetDisplayMode(mode);
    }
    if (m_speedGraph) {
        m_speedGraph->SetDisplayMode(mode);
    }
    if (m_elevationGraph) {
        m_elevationGraph->SetDisplayMode(mode);
    }
    if (m_temperatureGraph) {
        m_temperatureGraph->SetDisplayMode(mode);
    }
    // Cadence always stays as LINE_ONLY (no fill)
    if (m_cadenceGraph) {
        m_cadenceGraph->SetDisplayMode(GraphDisplayMode::LINE_ONLY);
    }

    // Update statistics display settings
    bool showAverage = m_graphControlPanel->IsShowAverage();
    bool showMedian = m_graphControlPanel->IsShowMedian();

    if (m_hrGraph) {
        m_hrGraph->SetShowAverage(showAverage);
        m_hrGraph->SetShowMedian(showMedian);
    }
    if (m_speedGraph) {
        m_speedGraph->SetShowAverage(showAverage);
        m_speedGraph->SetShowMedian(showMedian);
    }
    if (m_elevationGraph) {
        m_elevationGraph->SetShowAverage(showAverage);
        m_elevationGraph->SetShowMedian(showMedian);
    }
    if (m_temperatureGraph) {
        m_temperatureGraph->SetShowAverage(showAverage);
        m_temperatureGraph->SetShowMedian(showMedian);
    }
    if (m_cadenceGraph) {
        m_cadenceGraph->SetShowAverage(showAverage);
        m_cadenceGraph->SetShowMedian(showMedian);
    }
    for (MetricGraphPanel* g : {m_spo2Graph, m_stressGraph, m_respirationGraph}) {
        if (g) {
            g->SetDisplayMode(mode);
            g->SetShowAverage(showAverage);
            g->SetShowMedian(showMedian);
        }
    }

    // Update layout
    if (m_graphsContainer) {
        m_graphsContainer->Layout();
    }
    FitInside();  // Update scroll size
}

void ActivityDetailsPanel::OnGraphVisibilityChanged(wxCommandEvent& event) {
    UpdateGraphsDisplay();
}

void ActivityDetailsPanel::OnDisplayModeChanged(wxCommandEvent& event) {
    UpdateGraphsDisplay();
}

void ActivityDetailsPanel::OnStatisticsDisplayChanged(wxCommandEvent& event) {
    UpdateGraphsDisplay();
}
