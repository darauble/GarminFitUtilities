#pragma once

#include "TimeSeriesGraphPanel.hpp"
#include <vector>

struct HRZone {
    uint8_t minBpm;
    uint8_t maxBpm;
    wxColour color;
    wxString name;
};

class HeartRateGraphPanel : public TimeSeriesGraphPanel {
public:
    HeartRateGraphPanel(wxWindow* parent);

    void SetHRZones(const std::vector<HRZone>& zones);
    bool HasZonesConfigured() const { return !m_zones.empty(); }

    wxString GetGraphTitle() const override { return "Heart Rate"; }
    wxString GetYAxisLabel() const override { return "BPM"; }
    wxColour GetPrimaryColor() const override { return wxColour(255, 0, 0); }
    bool HasValidData() const override;

protected:
    void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) override;
    wxString GetTooltipText(size_t dataIndex) const override;
    void GetDataRange(double& minValue, double& maxValue) const override;
    double CalculateAverageInRange(double startTime, double endTime) const override;
    double CalculateMedianInRange(double startTime, double endTime) const override;

private:
    void DrawSimpleGraph(wxGraphicsContext* gc, const wxRect& plotArea);
    void DrawZonedGraph(wxGraphicsContext* gc, const wxRect& plotArea);
    HRZone GetZoneForBpm(uint8_t bpm) const;

    std::vector<HRZone> m_zones;
};
