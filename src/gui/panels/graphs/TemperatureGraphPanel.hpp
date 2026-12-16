#pragma once

#include "TimeSeriesGraphPanel.hpp"

class TemperatureGraphPanel : public TimeSeriesGraphPanel {
public:
    TemperatureGraphPanel(wxWindow* parent);

    wxString GetGraphTitle() const override { return "Temperature"; }
    wxString GetYAxisLabel() const override { return "°C"; }
    wxColour GetPrimaryColor() const override { return wxColour(255, 128, 0); }
    bool HasValidData() const override;

protected:
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    double CalculateAverageInRange(double startTime, double endTime) const override;
    double CalculateMedianInRange(double startTime, double endTime) const override;
};
