#pragma once

#include "TimeSeriesGraphPanel.hpp"

class CadenceGraphPanel : public TimeSeriesGraphPanel {
public:
    CadenceGraphPanel(wxWindow* parent);

    wxString GetGraphTitle() const override { return "Cadence"; }
    wxString GetYAxisLabel() const override { return "spm/rpm"; }
    wxColour GetPrimaryColor() const override { return wxColour(128, 0, 255); }
    bool HasValidData() const override;

protected:
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    double CalculateAverageInRange(double startTime, double endTime) const override;
    double CalculateMedianInRange(double startTime, double endTime) const override;
};
