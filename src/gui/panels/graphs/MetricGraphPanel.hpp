#pragma once

#include "TimeSeriesGraphPanel.hpp"

#include <functional>

// A line graph of one RecordPoint value (NaN = no value), configured instead of
// subclassed: used for the Health Snapshot's Pulse Ox, stress and respiration.
class MetricGraphPanel : public TimeSeriesGraphPanel {
public:
    using Accessor = std::function<double(const darauble::RecordPoint&)>;

    MetricGraphPanel(wxWindow* parent, const wxString& title, const wxString& unit,
                     const wxColour& color, Accessor accessor, const wxString& valueFormat = "%.0f");

    wxString GetGraphTitle() const override { return m_title; }
    wxString GetYAxisLabel() const override { return m_unit; }
    wxColour GetPrimaryColor() const override { return m_color; }
    wxString GetValueFormat() const override { return m_valueFormat; }
    bool HasValidData() const override;

protected:
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    double CalculateAverageInRange(double startTime, double endTime) const override;
    double CalculateMedianInRange(double startTime, double endTime) const override;

private:
    std::vector<double> ValuesInRange(double startTime, double endTime) const;

    wxString m_title;
    wxString m_unit;
    wxColour m_color;
    Accessor m_value;
    wxString m_valueFormat;
};
