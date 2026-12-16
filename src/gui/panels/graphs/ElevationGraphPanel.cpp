#include "ElevationGraphPanel.hpp"
#include <wx/graphics.h>
#include <algorithm>

ElevationGraphPanel::ElevationGraphPanel(wxWindow* parent)
    : TimeSeriesGraphPanel(parent)
{
}

double ElevationGraphPanel::AltitudeToMeters(int32_t altitudeScaled) const {
    // FIT stores: stored = (actual_meters + 500) * 5
    // So: actual_meters = stored / 5 - 500
    return (altitudeScaled / 5.0) - 500.0;
}

void ElevationGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    if (maxValue == minValue) {
        return;  // No elevation data or flat
    }

    // Create path for filled area (elevation is always filled)
    wxGraphicsPath path = gc->CreatePath();
    bool pathStarted = false;
    int firstX = 0, lastX = 0;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasAltitude()) {
            // Invalid value: close current path segment
            if (pathStarted) {
                // Close to X-axis and fill
                path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
                path.AddLineToPoint(firstX, plotArea.y + plotArea.height);
                path.CloseSubpath();
                gc->SetBrush(wxBrush(GetPrimaryColor()));
                gc->FillPath(path);

                // Draw line on top
                gc->SetPen(wxPen(GetPrimaryColor(), 2));
                gc->StrokePath(path);

                path = gc->CreatePath();
                pathStarted = false;
            }
            continue;
        }

        // Valid value: add to path
        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);
        double altitudeMeters = AltitudeToMeters(point.altitude);

        wxPoint screenPt = DataToScreen(timeFromStart, altitudeMeters, plotArea, minValue, maxValue);

        if (!pathStarted) {
            // Start from X-axis
            path.MoveToPoint(screenPt.x, plotArea.y + plotArea.height);
            path.AddLineToPoint(screenPt.x, screenPt.y);
            firstX = screenPt.x;
            pathStarted = true;
        } else {
            path.AddLineToPoint(screenPt.x, screenPt.y);
        }
        lastX = screenPt.x;
    }

    // Draw final segment
    if (pathStarted) {
        path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
        path.CloseSubpath();
        gc->SetBrush(wxBrush(GetPrimaryColor()));
        gc->FillPath(path);

        gc->SetPen(wxPen(GetPrimaryColor(), 2));
        gc->StrokePath(path);
    }
}

wxString ElevationGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }

    const auto& point = m_data->points[dataIndex];

    if (!point.hasAltitude()) {
        return wxEmptyString;
    }

    // Calculate time offset
    time_t timeOffset = point.timestamp - m_data->startTimestamp;
    int hours = timeOffset / 3600;
    int minutes = (timeOffset % 3600) / 60;
    int seconds = timeOffset % 60;

    wxString timeStr;
    if (hours > 0) {
        timeStr = wxString::Format("%d:%02d:%02d", hours, minutes, seconds);
    } else {
        timeStr = wxString::Format("%d:%02d", minutes, seconds);
    }

    double altitudeMeters = AltitudeToMeters(point.altitude);

    return wxString::Format("%s - %.0f m", timeStr, altitudeMeters);
}

void ElevationGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    if (!m_data || !m_data->hasData()) {
        minValue = 0;
        maxValue = 1000;  // Default range
        return;
    }

    double minAlt = 999999.0;
    double maxAlt = -999999.0;

    for (const auto& point : m_data->points) {
        if (point.hasAltitude()) {
            double altMeters = AltitudeToMeters(point.altitude);
            if (altMeters < minAlt) minAlt = altMeters;
            if (altMeters > maxAlt) maxAlt = altMeters;
        }
    }

    if (maxAlt < minAlt) {
        minValue = 0;
        maxValue = 1000;
        return;
    }

    // Add 10% padding
    double padding = (maxAlt - minAlt) * 0.1;
    if (padding < 10) padding = 10;  // Minimum 10m padding
    minValue = minAlt - padding;
    maxValue = maxAlt + padding;
}

// Note: Elevation graph does not show average/median lines
// Base class CalculateAverageInRange() and CalculateMedianInRange() return 0

bool ElevationGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }

    // Check if any point has valid altitude
    for (const auto& point : m_data->points) {
        if (point.hasAltitude()) {
            return true;
        }
    }

    return false;
}
