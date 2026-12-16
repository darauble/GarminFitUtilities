#pragma once

#include <wx/wx.h>
#include <wx/panel.h>
#include <wx/bitmap.h>
#include <wx/graphics.h>
#include "../../../parsers/record-data-scanner.hpp"

enum class GraphDisplayMode {
    FILLED,
    LINE_ONLY
};

struct ZoomState {
    double startTime;      // seconds from activity start (0-based)
    double endTime;        // seconds from activity start
    bool isZoomed;         // false = show full range

    ZoomState() : startTime(0), endTime(0), isZoomed(false) {}
};

class TimeSeriesGraphPanel : public wxPanel {
public:
    TimeSeriesGraphPanel(wxWindow* parent, wxWindowID id = wxID_ANY);
    virtual ~TimeSeriesGraphPanel() = default;

    // Data management
    void SetData(const darauble::TimeSeriesData* data);
    void ClearData();
    virtual bool HasValidData() const = 0;  // Check if graph has any valid data points

    // Display controls
    void SetDisplayMode(GraphDisplayMode mode);
    void SetZoomState(const ZoomState& zoom);
    void ResetZoom();
    void SetShowAverage(bool show);
    void SetShowMedian(bool show);

    // Graph properties (override in subclasses)
    virtual wxString GetGraphTitle() const = 0;
    virtual wxString GetYAxisLabel() const = 0;
    virtual wxColour GetPrimaryColor() const = 0;
    virtual wxString GetValueFormat() const { return "%.0f"; }  // Format for avg/median labels

protected:
    // Rendering (template method pattern)
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void OnMouseWheel(wxMouseEvent& event);
    void OnMouseLeftDown(wxMouseEvent& event);
    void OnMouseLeftUp(wxMouseEvent& event);
    void OnMouseMotion(wxMouseEvent& event);
    void OnMouseLeave(wxMouseEvent& event);

    // Subclass hooks
    virtual void DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) = 0;
    virtual wxString GetTooltipText(size_t dataIndex) const = 0;

    // Subclass must provide min/max for current data
    virtual void GetDataRange(double& minValue, double& maxValue) const = 0;

    // Subclass can override to calculate average/median
    virtual double CalculateAverageInRange(double startTime, double endTime) const { return 0; }
    virtual double CalculateMedianInRange(double startTime, double endTime) const { return 0; }

    // Coordinate transformation
    wxPoint DataToScreen(double time, double value, const wxRect& plotArea, double minValue, double maxValue) const;
    double ScreenXToDataTime(int screenX, const wxRect& plotArea) const;
    size_t FindNearestDataPoint(double timeFromStart) const;

    // Helper methods
    virtual wxRect GetPlotArea() const;  // Can be overridden for custom margins
    void DrawAxes(wxGraphicsContext* gc, const wxRect& plotArea);
    void DrawGridLines(wxGraphicsContext* gc, const wxRect& plotArea, double minValue, double maxValue);
    virtual void DrawAverageLine(wxGraphicsContext* gc, const wxRect& plotArea, double avgValue, double minValue, double maxValue);
    virtual void DrawMedianLine(wxGraphicsContext* gc, const wxRect& plotArea, double medianValue, double minValue, double maxValue);
    void DrawTooltip(wxDC& dc, const wxPoint& mousePos);
    void InvalidateCache();

    // Data access for subclasses
    const darauble::TimeSeriesData* m_data;
    ZoomState m_zoom;
    GraphDisplayMode m_displayMode;
    bool m_showAverage;
    bool m_showMedian;

    // Cached rendering
    wxBitmap m_cachedBitmap;
    bool m_needsRedraw;

    // Mouse interaction
    bool m_isDragging;
    wxPoint m_dragStart;
    double m_dragStartTime;
    wxPoint m_mousePos;
    bool m_showTooltip;
    size_t m_tooltipDataIndex;

    // Layout constants
    static constexpr int MARGIN_LEFT = 60;    // Space for Y-axis labels
    static constexpr int MARGIN_RIGHT = 20;
    static constexpr int MARGIN_TOP = 40;     // Space for title
    static constexpr int MARGIN_BOTTOM = 40;  // Space for X-axis labels

private:
    void RenderToCache();
    void ClampZoomBounds();
    double GetVisibleTimeRange() const;
    double GetVisibleTimeStart() const;

    wxDECLARE_EVENT_TABLE();
};
