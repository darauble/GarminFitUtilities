#include "GraphControlPanel.hpp"
#include <wx/statline.h>

// Define custom events
wxDEFINE_EVENT(EVT_GRAPH_VISIBILITY_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_DISPLAY_MODE_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(EVT_STATISTICS_DISPLAY_CHANGED, wxCommandEvent);

wxBEGIN_EVENT_TABLE(GraphControlPanel, wxPanel)
    EVT_CHECKBOX(ID_HR_CHECKBOX, GraphControlPanel::OnCheckboxChange)
    EVT_CHECKBOX(ID_SPEED_CHECKBOX, GraphControlPanel::OnCheckboxChange)
    EVT_CHECKBOX(ID_ELEVATION_CHECKBOX, GraphControlPanel::OnCheckboxChange)
    EVT_CHECKBOX(ID_TEMPERATURE_CHECKBOX, GraphControlPanel::OnCheckboxChange)
    EVT_CHECKBOX(ID_CADENCE_CHECKBOX, GraphControlPanel::OnCheckboxChange)
    EVT_RADIOBUTTON(ID_FILLED_RADIO, GraphControlPanel::OnDisplayModeChange)
    EVT_RADIOBUTTON(ID_LINE_RADIO, GraphControlPanel::OnDisplayModeChange)
    EVT_CHECKBOX(ID_SHOW_AVERAGE_CHECKBOX, GraphControlPanel::OnStatisticsDisplayChange)
    EVT_CHECKBOX(ID_SHOW_MEDIAN_CHECKBOX, GraphControlPanel::OnStatisticsDisplayChange)
wxEND_EVENT_TABLE()

GraphControlPanel::GraphControlPanel(wxWindow* parent, wxWindowID id)
    : wxPanel(parent, id)
{
    CreateLayout();
}

void GraphControlPanel::CreateLayout() {
    wxBoxSizer* mainSizer = new wxBoxSizer(wxHORIZONTAL);

    // Static box for graph visibility
    wxStaticBoxSizer* visibilitySizer = new wxStaticBoxSizer(wxHORIZONTAL, this, "Graphs");

    // Create checkboxes
    m_graphCheckboxes[GRAPH_HEART_RATE] = new wxCheckBox(this, ID_HR_CHECKBOX, "Heart Rate");
    m_graphCheckboxes[GRAPH_SPEED] = new wxCheckBox(this, ID_SPEED_CHECKBOX, "Speed/Pace");
    m_graphCheckboxes[GRAPH_ELEVATION] = new wxCheckBox(this, ID_ELEVATION_CHECKBOX, "Elevation");
    m_graphCheckboxes[GRAPH_TEMPERATURE] = new wxCheckBox(this, ID_TEMPERATURE_CHECKBOX, "Temperature");
    m_graphCheckboxes[GRAPH_CADENCE] = new wxCheckBox(this, ID_CADENCE_CHECKBOX, "Cadence");

    // All checked by default
    for (int i = 0; i < 5; i++) {
        m_graphCheckboxes[i]->SetValue(true);
        visibilitySizer->Add(m_graphCheckboxes[i], 0, wxALL, 5);
    }

    mainSizer->Add(visibilitySizer, 0, wxALL, 5);

    // Separator
    mainSizer->Add(new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLI_VERTICAL),
                   0, wxEXPAND | wxLEFT | wxRIGHT, 10);

    // Static box for display mode
    wxStaticBoxSizer* modeSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Display Mode");

    m_filledRadio = new wxRadioButton(this, ID_FILLED_RADIO, "Filled", wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    m_lineRadio = new wxRadioButton(this, ID_LINE_RADIO, "Line Only");

    m_filledRadio->SetValue(true);  // Default to filled mode

    modeSizer->Add(m_filledRadio, 0, wxALL, 5);
    modeSizer->Add(m_lineRadio, 0, wxALL, 5);

    mainSizer->Add(modeSizer, 0, wxALL, 5);

    // Separator
    mainSizer->Add(new wxStaticLine(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLI_VERTICAL),
                   0, wxEXPAND | wxLEFT | wxRIGHT, 10);

    // Static box for statistics display
    wxStaticBoxSizer* statsSizer = new wxStaticBoxSizer(wxVERTICAL, this, "Statistics");

    m_showAverageCheckbox = new wxCheckBox(this, ID_SHOW_AVERAGE_CHECKBOX, "Show Average");
    m_showMedianCheckbox = new wxCheckBox(this, ID_SHOW_MEDIAN_CHECKBOX, "Show Median");

    // Both checked by default
    m_showAverageCheckbox->SetValue(true);
    m_showMedianCheckbox->SetValue(true);

    statsSizer->Add(m_showAverageCheckbox, 0, wxALL, 5);
    statsSizer->Add(m_showMedianCheckbox, 0, wxALL, 5);

    mainSizer->Add(statsSizer, 0, wxALL, 5);

    SetSizer(mainSizer);
}

bool GraphControlPanel::IsGraphVisible(GraphType type) const {
    if (type < 0 || type >= 5) {
        return false;
    }
    return m_graphCheckboxes[type]->GetValue();
}

bool GraphControlPanel::IsFilledMode() const {
    return m_filledRadio->GetValue();
}

bool GraphControlPanel::IsShowAverage() const {
    return m_showAverageCheckbox->GetValue();
}

bool GraphControlPanel::IsShowMedian() const {
    return m_showMedianCheckbox->GetValue();
}

void GraphControlPanel::OnCheckboxChange(wxCommandEvent& event) {
    // Fire custom event to notify parent
    wxCommandEvent customEvent(EVT_GRAPH_VISIBILITY_CHANGED, GetId());
    customEvent.SetEventObject(this);
    ProcessWindowEvent(customEvent);
}

void GraphControlPanel::OnDisplayModeChange(wxCommandEvent& event) {
    // Fire custom event to notify parent
    wxCommandEvent customEvent(EVT_DISPLAY_MODE_CHANGED, GetId());
    customEvent.SetEventObject(this);
    ProcessWindowEvent(customEvent);
}

void GraphControlPanel::OnStatisticsDisplayChange(wxCommandEvent& event) {
    // Fire custom event to notify parent
    wxCommandEvent customEvent(EVT_STATISTICS_DISPLAY_CHANGED, GetId());
    customEvent.SetEventObject(this);
    ProcessWindowEvent(customEvent);
}
