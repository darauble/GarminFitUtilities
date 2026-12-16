#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <functional>

#include "ActivityShortener.hpp"

// Small speed graph of the whole activity with two draggable markers (the new start and
// end). The part that is going to be removed is grayed out.
class ShortenSpeedPanel : public wxPanel {
public:
    ShortenSpeedPanel(wxWindow* parent);

    // `info` must outlive the panel's use of it; nullptr clears the graph.
    void SetInfo(const darauble::ShortenInfo* info);
    // New start and end, seconds from the beginning of the activity.
    void SetRange(double start, double end);

    // Called while a marker is dragged (final = false) and when it is released (final = true).
    std::function<void(double start, double end, bool final)> onRangeChanged;

private:
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void OnLeftDown(wxMouseEvent& event);
    void OnLeftUp(wxMouseEvent& event);
    void OnMotion(wxMouseEvent& event);
    void OnCaptureLost(wxMouseCaptureLostEvent& event);

    wxRect PlotArea() const;
    double XToTime(int x) const;
    int TimeToX(double t) const;
    int HitMarker(int x) const;   // 0 = start, 1 = end, -1 = none

    const darauble::ShortenInfo* m_info {nullptr};
    double m_start {0.0};
    double m_end {0.0};
    int m_drag {-1};
};

// The GPS track without a map. The part that is going to be removed is shown in gray,
// the remaining part in color. The scale is fixed to the whole track so that it does
// not jump while the range is edited.
class ShortenTrackPanel : public wxPanel {
public:
    ShortenTrackPanel(wxWindow* parent);

    void SetInfo(const darauble::ShortenInfo* info);
    void SetRange(double start, double end);

private:
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);

    const darauble::ShortenInfo* m_info {nullptr};
    double m_start {0.0};
    double m_end {0.0};
};
