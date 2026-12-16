#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif
#include <wx/stattext.h>
#include <wx/sizer.h>
#include <wx/scrolwin.h>
#include <map>
#include <string>
#include "../models/ActivityData.hpp"
#include "../interfaces/IActivityPanel.hpp"
#include "../../parsers/session-scanner.hpp"
#include "../../parsers/record-data-scanner.hpp"
#include "graphs/HeartRateGraphPanel.hpp"
#include "graphs/SpeedGraphPanel.hpp"
#include "graphs/ElevationGraphPanel.hpp"
#include "graphs/TemperatureGraphPanel.hpp"
#include "graphs/CadenceGraphPanel.hpp"
#include "graphs/MetricGraphPanel.hpp"
#include "../../parsers/health-snapshot-scanner.hpp"
#include "graphs/GraphControlPanel.hpp"

// Custom static text that renders icon + text with different fonts
class SportHeaderText : public wxWindow {
public:
    SportHeaderText(wxWindow* parent, wxWindowID id, const wxFont& iconFont)
        : wxWindow(parent, id, wxDefaultPosition, wxDefaultSize),
          m_iconFont(iconFont),
          m_textFont(GetFont()) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &SportHeaderText::OnPaint, this);
    }

    void SetIconFont(const wxFont& font) {
        m_iconFont = font;
        Refresh();
    }

    void SetLabel(const wxString& label) override {
        m_fullText = label;
        InvalidateBestSize();
        Refresh();
    }

    wxString GetLabel() const override {
        return m_fullText;
    }

    wxSize DoGetBestSize() const override {
        wxClientDC dc(const_cast<SportHeaderText*>(this));

        wxString iconChar;
        wxString textPart = m_fullText;

        // Extract icon from text
        size_t spacePos = m_fullText.find(' ');
        if (spacePos != wxString::npos && spacePos > 0) {
            iconChar = m_fullText.substr(0, spacePos);
            textPart = m_fullText.substr(spacePos + 1);
        }

        int totalWidth = 0;
        int maxHeight = 0;

        // Measure icon
        if (!iconChar.IsEmpty() && m_iconFont.IsOk()) {
            dc.SetFont(m_iconFont);
            wxSize iconSize = dc.GetTextExtent(iconChar);
            totalWidth += iconSize.GetWidth() + 4;
            maxHeight = wxMax(maxHeight, iconSize.GetHeight());
        }

        // Measure text
        dc.SetFont(m_textFont);
        wxSize textSize = dc.GetTextExtent(textPart);
        totalWidth += textSize.GetWidth();
        maxHeight = wxMax(maxHeight, textSize.GetHeight());

        return wxSize(totalWidth + 4, maxHeight + 4);
    }

protected:
    void OnPaint(wxPaintEvent& event) {
        wxPaintDC dc(this);
        dc.SetBackground(wxBrush(GetBackgroundColour()));
        dc.Clear();

        if (m_fullText.IsEmpty()) return;

        // Extract icon character (first character before space)
        wxString iconChar;
        wxString textPart = m_fullText;

        // Find first space to separate icon from text
        size_t spacePos = m_fullText.find(' ');
        if (spacePos != wxString::npos && spacePos > 0) {
            iconChar = m_fullText.substr(0, spacePos);
            textPart = m_fullText.substr(spacePos + 1);
        }

        int x = 0;
        int y = (GetSize().GetHeight() - dc.GetCharHeight()) / 2;

        // Draw icon with icon font
        if (!iconChar.IsEmpty() && m_iconFont.IsOk()) {
            dc.SetFont(m_iconFont);
            dc.SetTextForeground(*wxBLACK);
            dc.DrawText(iconChar, x, y);

            // Get width of icon to offset text
            wxSize iconSize = dc.GetTextExtent(iconChar);
            x += iconSize.GetWidth() + 4;
        }

        // Draw rest of text with normal font
        dc.SetFont(m_textFont);
        dc.SetTextForeground(*wxBLACK);
        dc.DrawText(textPart, x, y);
    }

private:
    wxFont m_iconFont;
    wxFont m_textFont;
    wxString m_fullText;
};

// Activity categories for determining which metrics to display
enum class ActivityCategory {
    DISTANCE_BASED,      // Running, Walking, Cycling, Swimming - has distance, speed, pace
    SETS_BASED,          // Strength Training, HIIT - has reps and sets
    POSE_MOVE_BASED,     // Yoga, Pilates, Mobility, Jump Rope - has moves/poses count (future)
    TIME_BASED,          // Elliptical, Cardio, Meditation - primarily duration-based (future)
    DIVING,              // Diving activities - depth, dive time (future)
    HEALTH_SNAPSHOT,     // Health Snapshot (sport 60): HR, HRV, Pulse Ox, stress, respiration
    UNKNOWN              // Fallback to basic metrics
};

class ActivityDetailsPanel : public wxScrolledWindow, public IActivityPanel {
public:
    ActivityDetailsPanel(wxWindow* parent);
    virtual ~ActivityDetailsPanel() = default;

    // IActivityPanel interface
    void OnTabActivated(const std::string& activityFilePath) override;
    void OnTabDeactivated() override;

    // Clear the panel and show "No workout selected"
    void ClearSelection();

private:
    // Helper structure to track metric rows
    struct MetricRow {
        wxSizer* rowSizer;  // The horizontal sizer containing label + value
        wxStaticText* valueWidget;  // The value text widget
        wxSizer* parentSizer;  // The parent column sizer (needed for Show/Hide)
    };

    void CreateLayout();
    void CreateHeaderSection();
    void CreateColumnsSection();
    void CreateChartsSection();

    // Helper to create a label-value pair (returns metric row info)
    MetricRow AddMetricRow(wxSizer* sizer, const wxString& label, const wxString& initialValue = "--");

    // Helper to show/hide metric row based on value
    void SetMetricRowValue(MetricRow& row, const wxString& value);

    // UI components - Header
    wxString m_headerText;
    wxStaticText* m_activityNameText;
    SportHeaderText* m_dateFileText;
    wxFont m_iconFont;
    bool m_iconFontLoaded;

    // UI components - Columns
    wxBoxSizer* m_column1Sizer; // Activity
    wxBoxSizer* m_column2Sizer; // Training Details
    wxBoxSizer* m_column3Sizer; // Other Metrics
    wxBoxSizer* m_column4Sizer; // Devices

    // Column 1 metric storage (map-based for dynamic metrics)
    std::map<std::string, wxStaticText*> m_column1Values;  // metricId -> value widget
    std::map<std::string, wxStaticText*> m_column1Labels;  // metricId -> label widget

    // Column 2 metric rows
    MetricRow m_aerobicTERow;
    MetricRow m_anaerobicTERow;
    MetricRow m_exerciseLoadRow;
    MetricRow m_avgHeartRateRow;
    MetricRow m_maxHeartRateRow;
    MetricRow m_totalTimeRow;
    MetricRow m_workoutTimeRow;
    MetricRow m_totalCaloriesRow;
    MetricRow m_activeCaloriesRow;
    MetricRow m_totalMetRow;
    MetricRow m_avgRespirationRow;

    // Column 3 metric rows
    MetricRow m_avgTemperatureRow;
    MetricRow m_sweatLossRow;

    // Column 4 metric rows
    MetricRow m_productRow;
    MetricRow m_serialNumberRow;
    MetricRow m_batteryRow;

    // Sensor display widgets (dynamically created/destroyed)
    std::vector<wxWindow*> m_sensorWidgets;

    // Empty state labels for columns (shown when no metrics to display)
    wxStaticText* m_column1EmptyLabel;
    wxStaticText* m_column2EmptyLabel;
    wxStaticText* m_column3EmptyLabel;
    wxStaticText* m_column4EmptyLabel;

    wxBoxSizer* m_mainSizer;
    wxBoxSizer* m_contentSizer;
    wxBoxSizer* m_columnsSizer;
    wxStaticText* m_noSelectionText;

    bool m_hasSelection;
    std::string m_currentFilePath;
    darauble::ActivityData m_activityData;
    darauble::SessionData m_sessionData;  // Aggregated session data from m_activityData
    darauble::TimeSeriesData m_recordData;  // Time-series record data for graphs

    // Graph panels
    GraphControlPanel* m_graphControlPanel;
    wxPanel* m_graphsContainer;
    HeartRateGraphPanel* m_hrGraph;
    SpeedGraphPanel* m_speedGraph;
    ElevationGraphPanel* m_elevationGraph;
    TemperatureGraphPanel* m_temperatureGraph;
    CadenceGraphPanel* m_cadenceGraph;
    // Health Snapshot only
    MetricGraphPanel* m_spo2Graph = nullptr;
    MetricGraphPanel* m_stressGraph = nullptr;
    MetricGraphPanel* m_respirationGraph = nullptr;

    // Health Snapshot (sport 60): summary from HealthSnapshotScanner
    bool m_isSnapshot = false;
    darauble::HealthSnapshotData m_snapshot;
    wxStaticBoxSizer* m_col1Box = nullptr;
    wxStaticBoxSizer* m_col2Box = nullptr;
    wxStaticBoxSizer* m_col3Box = nullptr;
    wxButton* m_exportGpxButton = nullptr;
    void LoadSnapshot();
    void ApplySnapshotLayout();

    // Helper methods
    void LoadActivity(const std::string& fitFilePath);
    void LoadSessionData(const std::string& fitFilePath);
    void LoadRecordData(const std::string& fitFilePath);
    void UpdateMetricsFromSession();
    void UpdateSensorsDisplay();
    void ApplyHRZonesToGraph();
    void UpdateGraphsDisplay();
    void OnGraphVisibilityChanged(wxCommandEvent& event);
    void OnDisplayModeChanged(wxCommandEvent& event);
    void OnStatisticsDisplayChanged(wxCommandEvent& event);

    // Column 1 dynamic layout helpers
    ActivityCategory GetActivityCategory() const;
    void RebuildColumn1();
    void AddColumn1Metric(const std::string& metricId, const wxString& label);
    void UpdateColumn1Values();
    void SetMetricValue(const std::string& metricId, const wxString& label, const wxString& value);

    // Column visibility helpers
    wxStaticText* CreateEmptyLabel();
    void UpdateColumnVisibility(wxBoxSizer* columnSizer, wxStaticText*& emptyLabel);

    // Event IDs
    enum {
        ID_EXPORT_GPX = 2000
    };

    // Event handlers
    void OnActivityNameDoubleClick(wxMouseEvent& event);
    void OnExportGPX(wxCommandEvent& event);
};
