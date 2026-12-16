#include "SpeedGraphPanel.hpp"
#include "../../../utils/conversions.hpp"
#include <wx/graphics.h>
#include <algorithm>

using darauble::conversions::FormatPaceFromSpeed;

SpeedGraphPanel::SpeedGraphPanel(wxWindow* parent)
    : TimeSeriesGraphPanel(parent),
      m_sport(FIT_SPORT_GENERIC),
      m_subSport(FIT_SUB_SPORT_GENERIC)
{
    // Bind paint event to draw pace axis on top
    Bind(wxEVT_PAINT, &SpeedGraphPanel::OnPaint, this);
}

void SpeedGraphPanel::SetSport(uint8_t sport, uint8_t subSport) {
    m_sport = sport;
    m_subSport = subSport;
    InvalidateCache();
}

bool SpeedGraphPanel::IsPaceSport() const {
    return (m_sport == FIT_SPORT_RUNNING ||
            m_sport == FIT_SPORT_WALKING ||
            m_sport == FIT_SPORT_HIKING);
}

double SpeedGraphPanel::SpeedToKmH(uint32_t speedMPerSec1000) const {
    // speed is in m/s * 1000, convert to km/h
    return (speedMPerSec1000 / 1000.0) * 3.6;
}

wxString SpeedGraphPanel::FormatSpeed(uint32_t speedMPerSec1000) const {
    if (speedMPerSec1000 == FIT_UINT32_INVALID) {
        return "--";
    }

    double kmh = SpeedToKmH(speedMPerSec1000);

    if (IsPaceSport()) {
        // Format as pace (min/km) using utility function
        return wxString::FromUTF8(FormatPaceFromSpeed(kmh));
    } else {
        // Format as speed (km/h)
        return wxString::Format("%.1f", kmh);
    }
}

wxString SpeedGraphPanel::GetGraphTitle() const {
    return IsPaceSport() ? "Speed / Pace" : "Speed";
}

wxString SpeedGraphPanel::GetYAxisLabel() const {
    // Left Y-axis always shows speed in km/h
    return "km/h";
}

void SpeedGraphPanel::OnPaint(wxPaintEvent& event) {
    // Call base class to draw cached graph
    TimeSeriesGraphPanel::OnPaint(event);

    // Draw pace axis on top (only for pace sports, only if we have data)
    if (!IsPaceSport() || !m_data || !m_data->hasData()) {
        return;
    }

    wxPaintDC dc(this);
    wxGraphicsContext* gc = wxGraphicsContext::Create(dc);
    if (!gc) {
        return;
    }

    wxRect plotArea = GetPlotArea();
    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    if (maxValue > 0) {
        DrawPaceAxis(gc, plotArea, minValue, maxValue);
    }

    delete gc;
}

void SpeedGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    if (maxValue == 0) {
        return;  // No speed data
    }

    // Create path for filled area
    wxGraphicsPath path = gc->CreatePath();
    bool pathStarted = false;
    int firstX = 0, lastX = 0;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasSpeed()) {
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
        double speedKmH = SpeedToKmH(point.speed);

        // Always display speed normally (left Y-axis shows km/h)
        wxPoint screenPt = DataToScreen(timeFromStart, speedKmH, plotArea, minValue, maxValue);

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

    // Note: Pace axis is drawn separately in OnPaint to avoid clipping issues
}

void SpeedGraphPanel::DrawPaceAxis(wxGraphicsContext* gc, const wxRect& plotArea, double minSpeed, double maxSpeed) {
    // Draw right Y-axis line
    gc->SetPen(wxPen(wxColour(100, 100, 100), 1));
    gc->StrokeLine(plotArea.x + plotArea.width, plotArea.y,
                   plotArea.x + plotArea.width, plotArea.y + plotArea.height);

    // Draw pace labels (min/km) on right side, aligned with speed grid lines
    gc->SetFont(wxFont(9, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL), wxColour(80, 80, 80));

    double valueRange = maxSpeed - minSpeed;

    // Draw 6 pace tick marks aligned with speed grid (same as base class DrawGridLines)
    for (int i = 0; i <= 5; i++) {
        // Calculate Y position (same as speed grid)
        int y = plotArea.y + (plotArea.height * i) / 5;

        // Calculate which speed value this Y position represents (same formula as base class)
        // Top of graph (i=0) = maxSpeed, bottom (i=5) = minSpeed
        double speedAtThisY = maxSpeed - (valueRange * i / 5.0);

        // Skip if speed is too close to zero (would be infinity pace)
        if (speedAtThisY < 0.1) {
            continue;
        }

        // Convert speed to pace using utility function
        std::string paceStr = FormatPaceFromSpeed(speedAtThisY);
        wxString label = wxString::FromUTF8(paceStr);

        // Draw tick mark
        gc->StrokeLine(plotArea.x + plotArea.width, y,
                       plotArea.x + plotArea.width + 5, y);

        double textWidth, textHeight;
        gc->GetTextExtent(label, &textWidth, &textHeight);
        int textX = plotArea.x + plotArea.width + 8;
        int textY = y - textHeight / 2;
        gc->DrawText(label, textX, textY);
    }

    // Draw "min/km" label at top right
    gc->SetFont(wxFont(10, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD), wxColour(60, 60, 60));
    double textWidth, textHeight;
    gc->GetTextExtent("min/km", &textWidth, &textHeight);
    gc->DrawText("min/km", plotArea.x + plotArea.width + 8, plotArea.y - textHeight - 5);
}

wxString SpeedGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }

    const auto& point = m_data->points[dataIndex];

    if (!point.hasSpeed()) {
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

    double speedKmH = SpeedToKmH(point.speed);

    if (IsPaceSport()) {
        // Show both speed and pace using utility function
        std::string paceStr = FormatPaceFromSpeed(speedKmH);
        wxString paceFmt = wxString::FromUTF8(paceStr) + " min/km";

        return wxString::Format("%s - %.1f km/h (%s)", timeStr, speedKmH, paceFmt);
    } else {
        // Show speed only
        return wxString::Format("%s - %.1f km/h", timeStr, speedKmH);
    }
}

void SpeedGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    if (!m_data || !m_data->hasData()) {
        minValue = 0;
        maxValue = 20;  // Default max speed
        return;
    }

    double minSpeed = 999999.0;
    double maxSpeed = 0.0;

    for (const auto& point : m_data->points) {
        if (point.hasSpeed()) {
            double kmh = SpeedToKmH(point.speed);
            if (kmh < minSpeed) minSpeed = kmh;
            if (kmh > maxSpeed) maxSpeed = kmh;
        }
    }

    if (maxSpeed == 0) {
        minValue = 0;
        maxValue = 20;
        return;
    }

    // Add 10% padding
    double padding = (maxSpeed - minSpeed) * 0.1;
    minValue = std::max(0.0, minSpeed - padding);
    maxValue = maxSpeed + padding;
}

double SpeedGraphPanel::CalculateAverageInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    // Collect valid speed values in range
    std::vector<double> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasSpeed()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(SpeedToKmH(point.speed));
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

double SpeedGraphPanel::CalculateMedianInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    std::vector<double> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasSpeed()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(SpeedToKmH(point.speed));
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

bool SpeedGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }

    // Check if any point has valid speed
    for (const auto& point : m_data->points) {
        if (point.hasSpeed()) {
            return true;
        }
    }

    return false;
}

wxRect SpeedGraphPanel::GetPlotArea() const {
    wxSize size = GetClientSize();

    // For pace sports, add extra right margin for pace axis labels
    int rightMargin = IsPaceSport() ? 70 : MARGIN_RIGHT;

    return wxRect(MARGIN_LEFT, MARGIN_TOP,
                  size.GetWidth() - MARGIN_LEFT - rightMargin,
                  size.GetHeight() - MARGIN_TOP - MARGIN_BOTTOM);
}

void SpeedGraphPanel::DrawAverageLine(wxGraphicsContext* gc, const wxRect& plotArea,
                                       double avgValue, double minValue, double maxValue) {
    if (avgValue <= minValue || avgValue >= maxValue) {
        return;  // Out of range
    }

    // Calculate Y position for average value
    double valueRange = maxValue - minValue;
    double normalizedValue = (avgValue - minValue) / valueRange;
    int y = plotArea.y + plotArea.height - static_cast<int>(normalizedValue * plotArea.height);

    // Draw dashed line for average (blue)
    wxPen dashedPen(wxColour(0, 0, 255), 2, wxPENSTYLE_SHORT_DASH);
    gc->SetPen(dashedPen);
    gc->StrokeLine(plotArea.x, y, plotArea.x + plotArea.width, y);

    // Draw label - show both speed and pace for pace sports
    gc->SetFont(GetFont(), wxColour(0, 0, 255));
    wxString label;
    if (IsPaceSport()) {
        std::string paceStr = FormatPaceFromSpeed(avgValue);
        label = wxString::Format("Avg: %.1f km/h (%s /km)", avgValue, wxString::FromUTF8(paceStr));
    } else {
        label = wxString::Format("Avg: %.1f km/h", avgValue);
    }

    double textWidth, textHeight;
    gc->GetTextExtent(label, &textWidth, &textHeight);
    gc->DrawText(label, plotArea.x + plotArea.width - textWidth - 5, y - textHeight - 2);
}

void SpeedGraphPanel::DrawMedianLine(wxGraphicsContext* gc, const wxRect& plotArea,
                                      double medianValue, double minValue, double maxValue) {
    if (medianValue <= minValue || medianValue >= maxValue) {
        return;  // Out of range
    }

    // Calculate Y position for median value
    double valueRange = maxValue - minValue;
    double normalizedValue = (medianValue - minValue) / valueRange;
    int y = plotArea.y + plotArea.height - static_cast<int>(normalizedValue * plotArea.height);

    // Draw dashed line for median (green)
    wxPen dashedPen(wxColour(0, 128, 0), 2, wxPENSTYLE_LONG_DASH);
    gc->SetPen(dashedPen);
    gc->StrokeLine(plotArea.x, y, plotArea.x + plotArea.width, y);

    // Draw label - show both speed and pace for pace sports
    gc->SetFont(GetFont().Smaller(), wxColour(0, 128, 0));
    wxString label;
    if (IsPaceSport()) {
        std::string paceStr = FormatPaceFromSpeed(medianValue);
        label = wxString::Format("Median: %.1f km/h (%s /km)", medianValue, wxString::FromUTF8(paceStr));
    } else {
        label = wxString::Format("Median: %.1f km/h", medianValue);
    }

    double textWidth, textHeight;
    gc->GetTextExtent(label, &textWidth, &textHeight);
    gc->DrawText(label, plotArea.x + plotArea.width - textWidth - 5, y + 2);
}
