#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

enum GraphType {
    GRAPH_HEART_RATE = 0,
    GRAPH_SPEED = 1,
    GRAPH_ELEVATION = 2,
    GRAPH_TEMPERATURE = 3,
    GRAPH_CADENCE = 4
};

// Custom events for graph control changes
wxDECLARE_EVENT(EVT_GRAPH_VISIBILITY_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_DISPLAY_MODE_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_STATISTICS_DISPLAY_CHANGED, wxCommandEvent);

class GraphControlPanel : public wxPanel {
public:
    GraphControlPanel(wxWindow* parent, wxWindowID id = wxID_ANY);

    bool IsGraphVisible(GraphType type) const;
    bool IsFilledMode() const;
    bool IsShowAverage() const;
    bool IsShowMedian() const;

private:
    void CreateLayout();
    void OnCheckboxChange(wxCommandEvent& event);
    void OnDisplayModeChange(wxCommandEvent& event);
    void OnStatisticsDisplayChange(wxCommandEvent& event);

    wxCheckBox* m_graphCheckboxes[5];
    wxRadioButton* m_filledRadio;
    wxRadioButton* m_lineRadio;
    wxCheckBox* m_showAverageCheckbox;
    wxCheckBox* m_showMedianCheckbox;

    enum {
        ID_HR_CHECKBOX = 6000,
        ID_SPEED_CHECKBOX,
        ID_ELEVATION_CHECKBOX,
        ID_TEMPERATURE_CHECKBOX,
        ID_CADENCE_CHECKBOX,
        ID_FILLED_RADIO,
        ID_LINE_RADIO,
        ID_SHOW_AVERAGE_CHECKBOX,
        ID_SHOW_MEDIAN_CHECKBOX
    };

    wxDECLARE_EVENT_TABLE();
};
