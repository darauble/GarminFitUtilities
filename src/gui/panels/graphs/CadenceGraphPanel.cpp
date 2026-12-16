#include "CadenceGraphPanel.hpp"
#include <wx/graphics.h>
#include <algorithm>

CadenceGraphPanel::CadenceGraphPanel(wxWindow* parent)
    : TimeSeriesGraphPanel(parent)
{
}

void CadenceGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    if (maxValue == 0) {
        return;  // No cadence data
    }

    // Create path for line only (cadence is never filled)
    wxGraphicsPath path = gc->CreatePath();
    bool pathStarted = false;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasCadence()) {
            // Invalid value: draw current path segment and start new one
            if (pathStarted) {
                gc->SetPen(wxPen(GetPrimaryColor(), 2));
                gc->StrokePath(path);

                path = gc->CreatePath();
                pathStarted = false;
            }
            continue;
        }

        // Valid value: add to path
        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);
        double cadence = point.cadence;

        wxPoint screenPt = DataToScreen(timeFromStart, cadence, plotArea, minValue, maxValue);

        if (!pathStarted) {
            path.MoveToPoint(screenPt.x, screenPt.y);
            pathStarted = true;
        } else {
            path.AddLineToPoint(screenPt.x, screenPt.y);
        }
    }

    // Draw final segment
    if (pathStarted) {
        gc->SetPen(wxPen(GetPrimaryColor(), 2));
        gc->StrokePath(path);
    }
}

wxString CadenceGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }

    const auto& point = m_data->points[dataIndex];

    if (!point.hasCadence()) {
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

    return wxString::Format("%s - %d spm/rpm", timeStr, point.cadence);
}

void CadenceGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    if (!m_data || !m_data->hasData()) {
        minValue = 0;
        maxValue = 180;  // Default max cadence
        return;
    }

    uint8_t minCad = 255;
    uint8_t maxCad = 0;

    for (const auto& point : m_data->points) {
        if (point.hasCadence()) {
            if (point.cadence < minCad) minCad = point.cadence;
            if (point.cadence > maxCad) maxCad = point.cadence;
        }
    }

    if (maxCad == 0) {
        minValue = 0;
        maxValue = 180;
        return;
    }

    // Add 10% padding
    double padding = (maxCad - minCad) * 0.1;
    if (padding < 10) padding = 10;  // Minimum 10 units padding
    minValue = std::max(0.0, minCad - padding);
    maxValue = maxCad + padding;
}

double CadenceGraphPanel::CalculateAverageInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    // Collect valid cadence values in range
    std::vector<uint8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasCadence()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.cadence);
        }
    }

    if (values.empty()) {
        return 0;
    }

    // Use incremental averaging to avoid overflow
    float avg = 0.0f;
    for (size_t i = 0; i < values.size(); i++) {
        avg += (values[i] - avg) / (i + 1);
    }

    return avg;
}

double CadenceGraphPanel::CalculateMedianInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    std::vector<uint8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasCadence()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.cadence);
        }
    }

    if (values.empty()) {
        return 0;
    }

    // Sort to find median
    std::sort(values.begin(), values.end());

    size_t n = values.size();
    if (n % 2 == 0) {
        // Even number of values: average of two middle values
        return (values[n / 2 - 1] + values[n / 2]) / 2.0;
    } else {
        // Odd number of values: middle value
        return values[n / 2];
    }
}

bool CadenceGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }

    // Check if any point has valid cadence
    for (const auto& point : m_data->points) {
        if (point.hasCadence()) {
            return true;
        }
    }

    return false;
}
