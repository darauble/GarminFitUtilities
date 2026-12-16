#pragma once

#include "TimeSeriesGraphPanel.hpp"

class ElevationGraphPanel : public TimeSeriesGraphPanel {
public:
    ElevationGraphPanel(wxWindow* parent);

    wxString GetGraphTitle() const override { return "Elevation"; }
    wxString GetYAxisLabel() const override { return "meters"; }
    wxColour GetPrimaryColor() const override { return wxColour(139, 69, 19); }
    bool HasValidData() const override;

protected:
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    // Note: Does not override CalculateAverageInRange/CalculateMedianInRange (no avg/median lines for elevation)

private:
    double AltitudeToMeters(int32_t altitudeScaled) const;  // (meters * 5 + 500) -> meters
};
