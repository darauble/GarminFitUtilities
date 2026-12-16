#include "TimeSeriesGraphPanel.hpp"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <algorithm>
#include <cmath>

wxBEGIN_EVENT_TABLE(TimeSeriesGraphPanel, wxPanel)
    EVT_PAINT(TimeSeriesGraphPanel::OnPaint)
    EVT_SIZE(TimeSeriesGraphPanel::OnSize)
    EVT_MOUSEWHEEL(TimeSeriesGraphPanel::OnMouseWheel)
    EVT_LEFT_DOWN(TimeSeriesGraphPanel::OnMouseLeftDown)
    EVT_LEFT_UP(TimeSeriesGraphPanel::OnMouseLeftUp)
    EVT_MOTION(TimeSeriesGraphPanel::OnMouseMotion)
    EVT_LEAVE_WINDOW(TimeSeriesGraphPanel::OnMouseLeave)
wxEND_EVENT_TABLE()

TimeSeriesGraphPanel::TimeSeriesGraphPanel(wxWindow* parent, wxWindowID id)
    : wxPanel(parent, id, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
    , m_data(nullptr)
    , m_displayMode(GraphDisplayMode::FILLED)
    , m_showAverage(true)
    , m_showMedian(true)
    , m_needsRedraw(true)
    , m_isDragging(false)
    , m_dragStartTime(0)
    , m_showTooltip(false)
    , m_tooltipDataIndex(0)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
}

void TimeSeriesGraphPanel::SetData(const darauble::TimeSeriesData* data) {
    m_data = data;
    m_needsRedraw = true;
    ResetZoom();
    Refresh();
}

void TimeSeriesGraphPanel::ClearData() {
    m_data = nullptr;
    m_needsRedraw = true;
    Refresh();
}

void TimeSeriesGraphPanel::SetDisplayMode(GraphDisplayMode mode) {
    if (m_displayMode != mode) {
        m_displayMode = mode;
        m_needsRedraw = true;
        Refresh();
    }
}

void TimeSeriesGraphPanel::SetShowAverage(bool show) {
    if (m_showAverage != show) {
        m_showAverage = show;
        m_needsRedraw = true;
        Refresh();
    }
}

void TimeSeriesGraphPanel::SetShowMedian(bool show) {
    if (m_showMedian != show) {
        m_showMedian = show;
        m_needsRedraw = true;
        Refresh();
    }
}

void TimeSeriesGraphPanel::SetZoomState(const ZoomState& zoom) {
    m_zoom = zoom;
    ClampZoomBounds();
    m_needsRedraw = true;
    Refresh();
}

void TimeSeriesGraphPanel::ResetZoom() {
    m_zoom.isZoomed = false;
    m_zoom.startTime = 0;
    m_zoom.endTime = 0;
    if (m_data && m_data->hasData()) {
        double totalTime = static_cast<double>(m_data->endTimestamp - m_data->startTimestamp);
        m_zoom.endTime = totalTime;
    }
    m_needsRedraw = true;
}

void TimeSeriesGraphPanel::InvalidateCache() {
    m_needsRedraw = true;
    Refresh();
}

void TimeSeriesGraphPanel::OnPaint(wxPaintEvent& event) {
    wxAutoBufferedPaintDC dc(this);
    dc.Clear();

    if (!m_data || !m_data->hasData()) {
        // Draw "No data" message
        wxString msg = "No data available";
        dc.SetTextForeground(*wxLIGHT_GREY);
        wxSize textSize = dc.GetTextExtent(msg);
        wxSize clientSize = GetClientSize();
        dc.DrawText(msg, (clientSize.GetWidth() - textSize.GetWidth()) / 2,
                         (clientSize.GetHeight() - textSize.GetHeight()) / 2);
        return;
    }

    // Render to cache if needed
    if (m_needsRedraw) {
        RenderToCache();
        m_needsRedraw = false;
    }

    // Draw cached bitmap
    if (m_cachedBitmap.IsOk()) {
        dc.DrawBitmap(m_cachedBitmap, 0, 0, false);
    }

    // Draw tooltip on top (not cached)
    if (m_showTooltip) {
        DrawTooltip(dc, m_mousePos);
    }
}

void TimeSeriesGraphPanel::RenderToCache() {
    wxSize size = GetClientSize();
    if (size.GetWidth() <= 0 || size.GetHeight() <= 0) {
        return;
    }

    m_cachedBitmap = wxBitmap(size.GetWidth(), size.GetHeight());
    wxMemoryDC memDC(m_cachedBitmap);
    memDC.SetBackground(*wxWHITE_BRUSH);
    memDC.Clear();

    // Create graphics context for anti-aliased rendering
    wxGraphicsContext* gc = wxGraphicsContext::Create(memDC);
    if (!gc) {
        return;
    }

    wxRect plotArea = GetPlotArea();

    // Draw title
    gc->SetFont(GetFont().Bold().Larger(), *wxBLACK);
    double titleWidth, titleHeight;
    gc->GetTextExtent(GetGraphTitle(), &titleWidth, &titleHeight);
    gc->DrawText(GetGraphTitle(), (size.GetWidth() - titleWidth) / 2, 5);

    // Get data range from subclass
    double minValue = 0, maxValue = 100;
    GetDataRange(minValue, maxValue);

    // Draw grid and axes
    DrawGridLines(gc, plotArea, minValue, maxValue);
    DrawAxes(gc, plotArea);

    // Set clipping region to plot area to prevent drawing outside bounds
    memDC.SetClippingRegion(plotArea);

    // Let subclass draw the actual graph
    DrawGraph(gc, plotArea);

    // Draw average and median lines on top of graph
    double visibleStart = GetVisibleTimeStart();
    double visibleEnd = GetVisibleTimeStart() + GetVisibleTimeRange();
    double avgValue = CalculateAverageInRange(visibleStart, visibleEnd);
    double medianValue = CalculateMedianInRange(visibleStart, visibleEnd);

    if (m_showAverage && avgValue > 0) {
        DrawAverageLine(gc, plotArea, avgValue, minValue, maxValue);
    }
    if (m_showMedian && medianValue > 0) {
        DrawMedianLine(gc, plotArea, medianValue, minValue, maxValue);
    }

    // Remove clipping
    memDC.DestroyClippingRegion();

    delete gc;
}

void TimeSeriesGraphPanel::OnSize(wxSizeEvent& event) {
    m_needsRedraw = true;
    event.Skip();
}

void TimeSeriesGraphPanel::OnMouseWheel(wxMouseEvent& event) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    int rotation = event.GetWheelRotation();
    double zoomFactor = (rotation > 0) ? 0.8 : 1.25;  // Zoom in/out

    // Get mouse position in data time
    wxRect plotArea = GetPlotArea();
    double mouseTime = ScreenXToDataTime(event.GetPosition().x, plotArea);

    if (!m_zoom.isZoomed) {
        // First zoom
        double totalTime = static_cast<double>(m_data->endTimestamp - m_data->startTimestamp);
        m_zoom.startTime = 0;
        m_zoom.endTime = totalTime;
        m_zoom.isZoomed = true;
    }

    double currentRange = m_zoom.endTime - m_zoom.startTime;
    double newRange = currentRange * zoomFactor;

    // Keep mouse position fixed during zoom
    double ratioBeforeMouse = (mouseTime - m_zoom.startTime) / currentRange;
    m_zoom.startTime = mouseTime - ratioBeforeMouse * newRange;
    m_zoom.endTime = m_zoom.startTime + newRange;

    ClampZoomBounds();

    // Check if zoomed out to full range
    double totalTime = static_cast<double>(m_data->endTimestamp - m_data->startTimestamp);
    if (m_zoom.endTime - m_zoom.startTime >= totalTime * 0.99) {
        m_zoom.isZoomed = false;
        m_zoom.startTime = 0;
        m_zoom.endTime = totalTime;
    }

    m_needsRedraw = true;
    Refresh();
}

void TimeSeriesGraphPanel::OnMouseLeftDown(wxMouseEvent& event) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    m_isDragging = true;
    m_dragStart = event.GetPosition();
    m_dragStartTime = m_zoom.startTime;
    CaptureMouse();
}

void TimeSeriesGraphPanel::OnMouseLeftUp(wxMouseEvent& event) {
    if (m_isDragging) {
        m_isDragging = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
    }
}

void TimeSeriesGraphPanel::OnMouseMotion(wxMouseEvent& event) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    if (m_isDragging && event.LeftIsDown()) {
        // Pan
        wxPoint currentPos = event.GetPosition();
        int deltaX = currentPos.x - m_dragStart.x;

        wxRect plotArea = GetPlotArea();
        double timeRange = GetVisibleTimeRange();
        double pixelsToTime = timeRange / plotArea.width;
        double timeDelta = -deltaX * pixelsToTime;  // Negative: drag right = pan left

        m_zoom.startTime = m_dragStartTime + timeDelta;
        m_zoom.endTime = m_zoom.startTime + timeRange;
        m_zoom.isZoomed = true;

        ClampZoomBounds();

        m_needsRedraw = true;
        Refresh();
    } else {
        // Update tooltip
        wxRect plotArea = GetPlotArea();
        if (plotArea.Contains(event.GetPosition())) {
            double time = ScreenXToDataTime(event.GetPosition().x, plotArea);
            size_t nearestIdx = FindNearestDataPoint(time);

            if (nearestIdx < m_data->size()) {
                m_showTooltip = true;
                m_tooltipDataIndex = nearestIdx;
                m_mousePos = event.GetPosition();
                Refresh();
            } else {
                m_showTooltip = false;
                Refresh();
            }
        } else {
            m_showTooltip = false;
            Refresh();
        }
    }
}

void TimeSeriesGraphPanel::OnMouseLeave(wxMouseEvent& event) {
    m_showTooltip = false;
    Refresh();
}

wxRect TimeSeriesGraphPanel::GetPlotArea() const {
    wxSize size = GetClientSize();
    return wxRect(MARGIN_LEFT, MARGIN_TOP,
                  size.GetWidth() - MARGIN_LEFT - MARGIN_RIGHT,
                  size.GetHeight() - MARGIN_TOP - MARGIN_BOTTOM);
}

wxPoint TimeSeriesGraphPanel::DataToScreen(double time, double value, const wxRect& plotArea,
                                            double minValue, double maxValue) const {
    double timeRange = GetVisibleTimeRange();
    double timeStart = GetVisibleTimeStart();
    double normalizedTime = (time - timeStart) / timeRange;
    int x = plotArea.x + static_cast<int>(normalizedTime * plotArea.width);

    double valueRange = maxValue - minValue;
    if (valueRange == 0) valueRange = 1;
    double normalizedValue = (value - minValue) / valueRange;
    // Invert Y: high value = low screen Y
    int y = plotArea.y + plotArea.height - static_cast<int>(normalizedValue * plotArea.height);

    return wxPoint(x, y);
}

double TimeSeriesGraphPanel::ScreenXToDataTime(int screenX, const wxRect& plotArea) const {
    if (plotArea.width <= 0) return 0;
    double normalizedX = static_cast<double>(screenX - plotArea.x) / plotArea.width;
    return GetVisibleTimeStart() + normalizedX * GetVisibleTimeRange();
}

size_t TimeSeriesGraphPanel::FindNearestDataPoint(double timeFromStart) const {
    if (!m_data || m_data->points.empty()) {
        return 0;
    }

    time_t targetTime = m_data->startTimestamp + static_cast<time_t>(timeFromStart);
    size_t nearestIdx = 0;
    time_t minDiff = std::abs(m_data->points[0].timestamp - targetTime);

    for (size_t i = 1; i < m_data->points.size(); ++i) {
        time_t diff = std::abs(m_data->points[i].timestamp - targetTime);
        if (diff < minDiff) {
            minDiff = diff;
            nearestIdx = i;
        }
    }

    return nearestIdx;
}

void TimeSeriesGraphPanel::DrawAxes(wxGraphicsContext* gc, const wxRect& plotArea) {
    gc->SetPen(wxPen(*wxBLACK, 1));

    // Draw axes
    gc->StrokeLine(plotArea.x, plotArea.y, plotArea.x, plotArea.y + plotArea.height);  // Y-axis
    gc->StrokeLine(plotArea.x, plotArea.y + plotArea.height,
                   plotArea.x + plotArea.width, plotArea.y + plotArea.height);  // X-axis

    // Draw Y-axis label
    gc->SetFont(GetFont(), *wxBLACK);
    double labelWidth, labelHeight;
    gc->GetTextExtent(GetYAxisLabel(), &labelWidth, &labelHeight);
    gc->DrawText(GetYAxisLabel(), 5, (plotArea.y + plotArea.height / 2) - labelHeight / 2);

    // Draw X-axis time labels
    if (m_data && m_data->hasData()) {
        gc->SetFont(GetFont().Smaller(), wxColour(100, 100, 100));

        double visibleStart = GetVisibleTimeStart();
        double visibleEnd = GetVisibleTimeStart() + GetVisibleTimeRange();

        // Format start time (0:00 or actual start time if zoomed)
        wxString startLabel;
        int startMinutes = static_cast<int>(visibleStart) / 60;
        int startSeconds = static_cast<int>(visibleStart) % 60;
        if (startMinutes > 0) {
            startLabel = wxString::Format("%d:%02d", startMinutes, startSeconds);
        } else {
            startLabel = wxString::Format("0:%02d", startSeconds);
        }

        // Format end time
        wxString endLabel;
        int endMinutes = static_cast<int>(visibleEnd) / 60;
        int endSeconds = static_cast<int>(visibleEnd) % 60;
        endLabel = wxString::Format("%d:%02d", endMinutes, endSeconds);

        // Draw start label (left)
        double textWidth, textHeight;
        gc->GetTextExtent(startLabel, &textWidth, &textHeight);
        gc->DrawText(startLabel, plotArea.x - textWidth / 2, plotArea.y + plotArea.height + 5);

        // Draw end label (right)
        gc->GetTextExtent(endLabel, &textWidth, &textHeight);
        gc->DrawText(endLabel, plotArea.x + plotArea.width - textWidth / 2,
                     plotArea.y + plotArea.height + 5);

        // Draw intermediate time labels at grid line positions
        double timeRange = visibleEnd - visibleStart;
        for (int i = 1; i < 10; ++i) {
            double time = visibleStart + (timeRange * i / 10.0);
            int minutes = static_cast<int>(time) / 60;
            int seconds = static_cast<int>(time) % 60;
            wxString label = wxString::Format("%d:%02d", minutes, seconds);

            int x = plotArea.x + (plotArea.width * i) / 10;
            gc->GetTextExtent(label, &textWidth, &textHeight);
            gc->DrawText(label, x - textWidth / 2, plotArea.y + plotArea.height + 5);
        }
    }
}

void TimeSeriesGraphPanel::DrawGridLines(wxGraphicsContext* gc, const wxRect& plotArea,
                                          double minValue, double maxValue) {
    gc->SetPen(wxPen(wxColour(220, 220, 220), 1));
    gc->SetFont(GetFont().Smaller(), wxColour(100, 100, 100));

    double valueRange = maxValue - minValue;

    // Draw horizontal grid lines (5 lines) with Y-axis labels
    for (int i = 0; i <= 5; ++i) {
        int y = plotArea.y + (plotArea.height * i) / 5;

        // Draw grid line
        if (i > 0 && i < 5) {
            gc->StrokeLine(plotArea.x, y, plotArea.x + plotArea.width, y);
        }

        // Calculate and draw Y-axis label (inverted: i=0 is maxValue, i=5 is minValue)
        double value = maxValue - (valueRange * i / 5.0);
        wxString label = wxString::Format(GetValueFormat(), value);
        double textWidth, textHeight;
        gc->GetTextExtent(label, &textWidth, &textHeight);
        gc->DrawText(label, plotArea.x - textWidth - 5, y - textHeight / 2);
    }

    // Draw vertical grid lines (10 lines)
    for (int i = 1; i < 10; ++i) {
        int x = plotArea.x + (plotArea.width * i) / 10;
        gc->StrokeLine(x, plotArea.y, x, plotArea.y + plotArea.height);
    }
}

void TimeSeriesGraphPanel::DrawAverageLine(wxGraphicsContext* gc, const wxRect& plotArea,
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

    // Draw label
    gc->SetFont(GetFont(), wxColour(0, 0, 255));
    wxString formatStr = "Avg: " + GetValueFormat();
    wxString label = wxString::Format(formatStr, avgValue);
    double textWidth, textHeight;
    gc->GetTextExtent(label, &textWidth, &textHeight);
    gc->DrawText(label, plotArea.x + plotArea.width - textWidth - 5, y - textHeight - 2);
}

void TimeSeriesGraphPanel::DrawMedianLine(wxGraphicsContext* gc, const wxRect& plotArea,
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

    // Draw label
    gc->SetFont(GetFont().Smaller(), wxColour(0, 128, 0));
    wxString formatStr = "Median: " + GetValueFormat();
    wxString label = wxString::Format(formatStr, medianValue);
    double textWidth, textHeight;
    gc->GetTextExtent(label, &textWidth, &textHeight);
    gc->DrawText(label, plotArea.x + plotArea.width - textWidth - 5, y + 2);
}

void TimeSeriesGraphPanel::DrawTooltip(wxDC& dc, const wxPoint& mousePos) {
    if (!m_showTooltip || m_tooltipDataIndex >= m_data->size()) {
        return;
    }

    wxString tooltipText = GetTooltipText(m_tooltipDataIndex);

    // Measure text
    dc.SetFont(GetFont());
    wxSize textSize = dc.GetTextExtent(tooltipText);
    wxSize boxSize(textSize.GetWidth() + 10, textSize.GetHeight() + 6);

    // Position tooltip (offset from mouse, avoid clipping)
    wxPoint boxPos = mousePos + wxSize(10, 10);
    wxSize clientSize = GetClientSize();

    if (boxPos.x + boxSize.GetWidth() > clientSize.GetWidth()) {
        boxPos.x = mousePos.x - boxSize.GetWidth() - 10;
    }
    if (boxPos.y + boxSize.GetHeight() > clientSize.GetHeight()) {
        boxPos.y = mousePos.y - boxSize.GetHeight() - 10;
    }

    // Draw background
    dc.SetBrush(wxBrush(wxColour(255, 255, 220)));
    dc.SetPen(wxPen(*wxBLACK, 1));
    dc.DrawRectangle(boxPos, boxSize);

    // Draw text
    dc.SetTextForeground(*wxBLACK);
    dc.DrawText(tooltipText, boxPos.x + 5, boxPos.y + 3);
}

void TimeSeriesGraphPanel::ClampZoomBounds() {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    double totalTime = static_cast<double>(m_data->endTimestamp - m_data->startTimestamp);

    // Clamp to valid range
    if (m_zoom.startTime < 0) {
        double delta = -m_zoom.startTime;
        m_zoom.startTime = 0;
        m_zoom.endTime += delta;
    }
    if (m_zoom.endTime > totalTime) {
        double delta = m_zoom.endTime - totalTime;
        m_zoom.endTime = totalTime;
        m_zoom.startTime -= delta;
    }
    m_zoom.startTime = std::max(0.0, m_zoom.startTime);
    m_zoom.endTime = std::min(totalTime, m_zoom.endTime);
}

double TimeSeriesGraphPanel::GetVisibleTimeRange() const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    if (m_zoom.isZoomed) {
        return m_zoom.endTime - m_zoom.startTime;
    } else {
        return static_cast<double>(m_data->endTimestamp - m_data->startTimestamp);
    }
}

double TimeSeriesGraphPanel::GetVisibleTimeStart() const {
    if (m_zoom.isZoomed) {
        return m_zoom.startTime;
    } else {
        return 0;
    }
}
