#include "TemperatureGraphPanel.hpp"
#include <wx/graphics.h>
#include <algorithm>

TemperatureGraphPanel::TemperatureGraphPanel(wxWindow* parent)
    : TimeSeriesGraphPanel(parent)
{
}

void TemperatureGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    if (maxValue == minValue) {
        return;  // No temperature data
    }

    // Create path for filled area or line
    wxGraphicsPath path = gc->CreatePath();
    bool pathStarted = false;
    int firstX = 0, lastX = 0;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasTemperature()) {
            // Invalid value: close current path segment
            if (pathStarted) {
                if (m_displayMode == GraphDisplayMode::FILLED) {
                    // Close to X-axis
                    path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
                    path.AddLineToPoint(firstX, plotArea.y + plotArea.height);
                    path.CloseSubpath();
                    gc->SetBrush(wxBrush(GetPrimaryColor()));
                    gc->FillPath(path);
                }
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
        double temperature = point.temperature;  // Already in Celsius

        wxPoint screenPt = DataToScreen(timeFromStart, temperature, plotArea, minValue, maxValue);

        if (!pathStarted) {
            if (m_displayMode == GraphDisplayMode::FILLED) {
                // Start from X-axis
                path.MoveToPoint(screenPt.x, plotArea.y + plotArea.height);
                path.AddLineToPoint(screenPt.x, screenPt.y);
                firstX = screenPt.x;
            } else {
                path.MoveToPoint(screenPt.x, screenPt.y);
            }
            pathStarted = true;
        } else {
            path.AddLineToPoint(screenPt.x, screenPt.y);
        }
        lastX = screenPt.x;
    }

    // Draw final segment
    if (pathStarted) {
        if (m_displayMode == GraphDisplayMode::FILLED) {
            path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
            path.CloseSubpath();
            gc->SetBrush(wxBrush(GetPrimaryColor()));
            gc->FillPath(path);
        }
        gc->SetPen(wxPen(GetPrimaryColor(), 2));
        gc->StrokePath(path);
    }
}

wxString TemperatureGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }

    const auto& point = m_data->points[dataIndex];

    if (!point.hasTemperature()) {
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

    return wxString::Format("%s - %d°C", timeStr, point.temperature);
}

void TemperatureGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    if (!m_data || !m_data->hasData()) {
        minValue = 0;
        maxValue = 30;  // Default range
        return;
    }

    int8_t minTemp = 127;
    int8_t maxTemp = -128;

    for (const auto& point : m_data->points) {
        if (point.hasTemperature()) {
            if (point.temperature < minTemp) minTemp = point.temperature;
            if (point.temperature > maxTemp) maxTemp = point.temperature;
        }
    }

    if (maxTemp < minTemp) {
        minValue = 0;
        maxValue = 30;
        return;
    }

    // Add padding (at least 2 degrees)
    double padding = std::max(2.0, (maxTemp - minTemp) * 0.1);
    minValue = minTemp - padding;
    maxValue = maxTemp + padding;
}

double TemperatureGraphPanel::CalculateAverageInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    // Collect valid temperature values in range
    std::vector<int8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasTemperature()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.temperature);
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

double TemperatureGraphPanel::CalculateMedianInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    std::vector<int8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasTemperature()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.temperature);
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

bool TemperatureGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }

    // Check if any point has valid temperature
    for (const auto& point : m_data->points) {
        if (point.hasTemperature()) {
            return true;
        }
    }

    return false;
}
