#pragma once

#include "TimeSeriesGraphPanel.hpp"
#include "../../../metadata/fit_profile_ext.hpp"

class SpeedGraphPanel : public TimeSeriesGraphPanel {
public:
    SpeedGraphPanel(wxWindow* parent);

    void SetSport(uint8_t sport, uint8_t subSport);

    wxString GetGraphTitle() const override;
    wxString GetYAxisLabel() const override;
    wxColour GetPrimaryColor() const override { return wxColour(0, 128, 255); }
    wxString GetValueFormat() const override { return "%.2f"; }
    bool HasValidData() const override;

protected:
    void OnPaint(wxPaintEvent& event);  // Override to draw pace axis after cache
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    double CalculateAverageInRange(double startTime, double endTime) const override;
    double CalculateMedianInRange(double startTime, double endTime) const override;
    wxRect GetPlotArea() const override;  // Override to add extra right margin for pace axis
    void DrawAverageLine(wxGraphicsContext* gc, const wxRect& plotArea, double avgValue, double minValue, double maxValue) override;
    void DrawMedianLine(wxGraphicsContext* gc, const wxRect& plotArea, double medianValue, double minValue, double maxValue) override;

private:
    bool IsPaceSport() const;  // true for running/walking, false for cycling
    double SpeedToKmH(uint32_t speedMPerSec1000) const;  // m/s * 1000 -> km/h
    wxString FormatSpeed(uint32_t speedMPerSec1000) const;  // Format as speed or pace
    void DrawPaceAxis(wxGraphicsContext* gc, const wxRect& plotArea, double minSpeed, double maxSpeed);  // Draw right Y-axis with pace

    uint8_t m_sport;
    uint8_t m_subSport;
};
