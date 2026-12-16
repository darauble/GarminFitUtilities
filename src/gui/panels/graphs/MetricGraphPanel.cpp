#include "MetricGraphPanel.hpp"

#include <wx/graphics.h>

#include <algorithm>
#include <cmath>

MetricGraphPanel::MetricGraphPanel(wxWindow* parent, const wxString& title, const wxString& unit,
                                   const wxColour& color, Accessor accessor, const wxString& valueFormat)
    : TimeSeriesGraphPanel(parent),
      m_title(title),
      m_unit(unit),
      m_color(color),
      m_value(std::move(accessor)),
      m_valueFormat(valueFormat)
{
}

void MetricGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!HasValidData()) {
        return;
    }

    double minValue, maxValue;
    GetDataRange(minValue, maxValue);

    const bool filled = m_displayMode == GraphDisplayMode::FILLED;
    wxColour fill(m_color.Red(), m_color.Green(), m_color.Blue(), 70);
    const double bottom = plotArea.GetBottom();

    // One segment per run of valid values; gaps stay empty.
    std::vector<wxPoint2DDouble> segment;
    auto flush = [&]() {
        if (segment.size() >= 2) {
            if (filled) {
                wxGraphicsPath area = gc->CreatePath();
                area.MoveToPoint(segment.front().m_x, bottom);
                for (const auto& p : segment) area.AddLineToPoint(p);
                area.AddLineToPoint(segment.back().m_x, bottom);
                area.CloseSubpath();
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->SetBrush(wxBrush(fill));
                gc->FillPath(area);
            }
            wxGraphicsPath line = gc->CreatePath();
            line.MoveToPoint(segment.front());
            for (size_t i = 1; i < segment.size(); ++i) line.AddLineToPoint(segment[i]);
            gc->SetPen(wxPen(m_color, 2));
            gc->StrokePath(line);
        }
        segment.clear();
    };

    for (const auto& point : m_data->points) {
        double v = m_value(point);
        if (std::isnan(v)) {
            flush();
            continue;
        }
        double t = static_cast<double>(point.timestamp - m_data->startTimestamp);
        wxPoint p = DataToScreen(t, v, plotArea, minValue, maxValue);
        segment.emplace_back(p.x, p.y);
    }
    flush();
}

wxString MetricGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }
    const auto& point = m_data->points[dataIndex];
    double v = m_value(point);
    if (std::isnan(v)) {
        return wxEmptyString;
    }

    time_t offset = point.timestamp - m_data->startTimestamp;
    int hours = offset / 3600, minutes = (offset % 3600) / 60, seconds = offset % 60;
    wxString timeStr = hours > 0 ? wxString::Format("%d:%02d:%02d", hours, minutes, seconds)
                                 : wxString::Format("%d:%02d", minutes, seconds);
    return timeStr + " - " + wxString::Format(m_valueFormat, v) + " " + m_unit;
}

void MetricGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    double lo = INFINITY, hi = -INFINITY;
    if (m_data) {
        for (const auto& point : m_data->points) {
            double v = m_value(point);
            if (!std::isnan(v)) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
        }
    }
    if (!std::isfinite(lo)) {
        minValue = 0;
        maxValue = 100;
        return;
    }
    double padding = std::max((hi - lo) * 0.1, 1.0);
    minValue = std::max(0.0, lo - padding);
    maxValue = hi + padding;
}

std::vector<double> MetricGraphPanel::ValuesInRange(double startTime, double endTime) const {
    std::vector<double> values;
    if (!m_data) {
        return values;
    }
    for (const auto& point : m_data->points) {
        double v = m_value(point);
        double t = static_cast<double>(point.timestamp - m_data->startTimestamp);
        if (!std::isnan(v) && t >= startTime && t <= endTime) {
            values.push_back(v);
        }
    }
    return values;
}

double MetricGraphPanel::CalculateAverageInRange(double startTime, double endTime) const {
    std::vector<double> values = ValuesInRange(startTime, endTime);
    if (values.empty()) {
        return 0;
    }
    double sum = 0;
    for (double v : values) sum += v;
    return sum / values.size();
}

double MetricGraphPanel::CalculateMedianInRange(double startTime, double endTime) const {
    std::vector<double> values = ValuesInRange(startTime, endTime);
    if (values.empty()) {
        return 0;
    }
    std::sort(values.begin(), values.end());
    size_t n = values.size();
    return n % 2 == 0 ? (values[n / 2 - 1] + values[n / 2]) / 2.0 : values[n / 2];
}

bool MetricGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }
    return std::any_of(m_data->points.begin(), m_data->points.end(),
                       [this](const darauble::RecordPoint& p) { return !std::isnan(m_value(p)); });
}
