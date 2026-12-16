#include "ShortenGraphPanels.hpp"

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

#include <algorithm>
#include <cmath>

namespace {

const wxColour LINE_COLOR(30, 120, 200);
const wxColour CUT_COLOR(120, 120, 120, 110);
const wxColour MARKER_COLOR(200, 40, 40);
const wxColour GRID_COLOR(225, 225, 225);
const wxColour TEXT_COLOR(100, 100, 100);

double niceCeil(double value) {
    if (value <= 0) return 1.0;
    double magnitude = std::pow(10.0, std::floor(std::log10(value)));
    double scaled = value / magnitude;
    double nice = scaled <= 1 ? 1 : scaled <= 2 ? 2 : scaled <= 5 ? 5 : 10;
    return nice * magnitude;
}

}

// ---------------------------------------------------------------- ShortenSpeedPanel

ShortenSpeedPanel::ShortenSpeedPanel(wxWindow* parent) :
    wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(360, 190)));

    Bind(wxEVT_PAINT, &ShortenSpeedPanel::OnPaint, this);
    Bind(wxEVT_SIZE, &ShortenSpeedPanel::OnSize, this);
    Bind(wxEVT_LEFT_DOWN, &ShortenSpeedPanel::OnLeftDown, this);
    Bind(wxEVT_LEFT_UP, &ShortenSpeedPanel::OnLeftUp, this);
    Bind(wxEVT_MOTION, &ShortenSpeedPanel::OnMotion, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &ShortenSpeedPanel::OnCaptureLost, this);
}

void ShortenSpeedPanel::SetInfo(const darauble::ShortenInfo* info) {
    m_info = info;
    m_start = 0;
    m_end = info ? info->duration : 0;
    Refresh();
}

void ShortenSpeedPanel::SetRange(double start, double end) {
    m_start = start;
    m_end = end;
    Refresh();
}

void ShortenSpeedPanel::OnSize(wxSizeEvent& event) {
    Refresh();
    event.Skip();
}

wxRect ShortenSpeedPanel::PlotArea() const {
    wxSize size = GetClientSize();
    int left = FromDIP(44), right = FromDIP(12), top = FromDIP(22), bottom = FromDIP(24);
    return wxRect(left, top, std::max(10, size.GetWidth() - left - right), std::max(10, size.GetHeight() - top - bottom));
}

double ShortenSpeedPanel::XToTime(int x) const {
    wxRect plot = PlotArea();
    double duration = m_info ? m_info->duration : 1.0;
    return std::clamp((x - plot.GetLeft()) / static_cast<double>(plot.GetWidth()) * duration, 0.0, duration);
}

int ShortenSpeedPanel::TimeToX(double t) const {
    wxRect plot = PlotArea();
    double duration = m_info && m_info->duration > 0 ? m_info->duration : 1.0;
    return plot.GetLeft() + static_cast<int>(std::lround(t / duration * plot.GetWidth()));
}

int ShortenSpeedPanel::HitMarker(int x) const {
    int dStart = std::abs(x - TimeToX(m_start));
    int dEnd = std::abs(x - TimeToX(m_end));
    int tolerance = FromDIP(8);

    if (dStart > tolerance && dEnd > tolerance) return -1;

    // The markers can sit on top of each other (e.g. at the ends); prefer the one that can move that way.
    if (dStart == dEnd) return x < TimeToX(m_start) ? 0 : 1;

    return dStart < dEnd ? 0 : 1;
}

void ShortenSpeedPanel::OnLeftDown(wxMouseEvent& event) {
    if (!m_info || m_info->duration <= 0) return;

    m_drag = HitMarker(event.GetX());

    if (m_drag < 0) {
        // Not on a marker: move the nearest one here.
        double t = XToTime(event.GetX());
        m_drag = std::fabs(t - m_start) <= std::fabs(t - m_end) ? 0 : 1;
    }

    CaptureMouse();
    OnMotion(event);
}

void ShortenSpeedPanel::OnLeftUp(wxMouseEvent& event) {
    if (m_drag < 0) return;

    if (HasCapture()) ReleaseMouse();

    m_drag = -1;

    if (onRangeChanged) onRangeChanged(m_start, m_end, true);
}

void ShortenSpeedPanel::OnCaptureLost(wxMouseCaptureLostEvent&) {
    m_drag = -1;
}

void ShortenSpeedPanel::OnMotion(wxMouseEvent& event) {
    if (!m_info) return;

    if (m_drag < 0) {
        SetCursor(HitMarker(event.GetX()) >= 0 ? wxCursor(wxCURSOR_SIZEWE) : wxNullCursor);
        return;
    }

    if (!event.LeftIsDown()) return;

    double t = std::round(XToTime(event.GetX()));

    if (m_drag == 0) {
        m_start = std::clamp(t, 0.0, std::max(0.0, std::floor(m_end) - 1.0));
    } else {
        m_end = std::clamp(t, std::min(m_info->duration, std::floor(m_start) + 1.0), m_info->duration);

        // Snap to the full length at the right edge.
        if (event.GetX() >= PlotArea().GetRight()) m_end = m_info->duration;
    }

    Refresh();

    if (onRangeChanged) onRangeChanged(m_start, m_end, false);
}

void ShortenSpeedPanel::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));

    if (!gc) return;

    wxRect plot = PlotArea();
    wxFont small = GetFont().Smaller();

    gc->SetFont(small, TEXT_COLOR);

    if (!m_info || m_info->duration <= 0) {
        gc->DrawText("No activity", plot.GetLeft() + 10, plot.GetTop() + 10);
        return;
    }

    if (!m_info->hasSpeed) {
        gc->DrawText("No speed data in this activity", plot.GetLeft() + 10, plot.GetTop() + 10);
    }

    // Value range.
    double maxSpeed = 0;

    for (const auto& s : m_info->samples) {
        if (!std::isnan(s.speed)) maxSpeed = std::max(maxSpeed, s.speed * 3.6);
    }

    double yMax = niceCeil(std::max(maxSpeed * 1.05, 1.0));
    auto yOf = [&](double kmh) { return plot.GetBottom() - static_cast<int>(std::lround(kmh / yMax * plot.GetHeight())); };

    // Grid and labels.
    gc->SetPen(wxPen(GRID_COLOR, 1));

    for (int i = 0; i <= 4; i++) {
        double value = yMax * i / 4.0;
        int y = yOf(value);
        gc->StrokeLine(plot.GetLeft(), y, plot.GetRight(), y);
        wxString label = wxString::Format(yMax >= 10 ? "%.0f" : "%.1f", value);
        double w, h;
        gc->GetTextExtent(label, &w, &h);
        gc->DrawText(label, plot.GetLeft() - w - FromDIP(4), y - h / 2);
    }

    int ticks = std::max(2, plot.GetWidth() / FromDIP(80));

    for (int i = 0; i <= ticks; i++) {
        double t = m_info->duration * i / ticks;
        int x = TimeToX(t);
        wxString label = darauble::ActivityShortener::formatTime(t);
        double w, h;
        gc->GetTextExtent(label, &w, &h);
        double lx = std::clamp(x - w / 2, 0.0, static_cast<double>(GetClientSize().GetWidth()) - w);
        gc->DrawText(label, lx, plot.GetBottom() + FromDIP(4));
    }

    gc->DrawText("km/h", FromDIP(4), FromDIP(4));

    // Speed line.
    {
        wxGraphicsPath path = gc->CreatePath();
        bool open = false;

        for (const auto& s : m_info->samples) {
            if (std::isnan(s.speed)) {
                open = false;
                continue;
            }

            double x = TimeToX(s.t), y = yOf(s.speed * 3.6);

            if (!open) {
                path.MoveToPoint(x, y);
                open = true;
            } else {
                path.AddLineToPoint(x, y);
            }
        }

        gc->SetPen(wxPen(LINE_COLOR, std::max(1, FromDIP(1))));
        gc->StrokePath(path);
    }

    // Removed parts and the markers.
    int xs = TimeToX(m_start), xe = TimeToX(m_end);

    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->SetBrush(wxBrush(CUT_COLOR));

    if (xs > plot.GetLeft()) {
        gc->DrawRectangle(plot.GetLeft(), plot.GetTop(), xs - plot.GetLeft(), plot.GetHeight());
    }

    if (xe < plot.GetRight()) {
        gc->DrawRectangle(xe, plot.GetTop(), plot.GetRight() - xe, plot.GetHeight());
    }

    wxPen dotted(MARKER_COLOR, std::max(2, FromDIP(2)), wxPENSTYLE_DOT);
    gc->SetPen(dotted);
    gc->SetFont(small, MARKER_COLOR);

    auto drawMarker = [&](int x, double t, bool alignRight) {
        gc->StrokeLine(x, plot.GetTop() - FromDIP(4), x, plot.GetBottom());

        wxString label = darauble::ActivityShortener::formatTime(t);
        double w, h;
        gc->GetTextExtent(label, &w, &h);
        double lx = alignRight ? x - w - FromDIP(3) : x + FromDIP(3);

        // Keep the label inside the panel: flip to the other side of the line if needed.
        if (lx + w > GetClientSize().GetWidth() - FromDIP(2)) lx = x - w - FromDIP(3);
        if (lx < FromDIP(2)) lx = x + FromDIP(3);

        gc->DrawText(label, lx, FromDIP(3));
    };

    if (m_start > 0) drawMarker(xs, m_start, true);
    if (m_end < m_info->duration) drawMarker(xe, m_end, false);
}

// ---------------------------------------------------------------- ShortenTrackPanel

ShortenTrackPanel::ShortenTrackPanel(wxWindow* parent) :
    wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(FromDIP(wxSize(220, 190)));

    Bind(wxEVT_PAINT, &ShortenTrackPanel::OnPaint, this);
    Bind(wxEVT_SIZE, &ShortenTrackPanel::OnSize, this);
}

void ShortenTrackPanel::SetInfo(const darauble::ShortenInfo* info) {
    m_info = info;
    m_start = 0;
    m_end = info ? info->duration : 0;
    Refresh();
}

void ShortenTrackPanel::SetRange(double start, double end) {
    m_start = start;
    m_end = end;
    Refresh();
}

void ShortenTrackPanel::OnSize(wxSizeEvent& event) {
    Refresh();
    event.Skip();
}

void ShortenTrackPanel::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));

    if (!gc) return;

    gc->SetFont(GetFont().Smaller(), TEXT_COLOR);

    wxSize size = GetClientSize();
    int margin = FromDIP(14);

    if (!m_info || !m_info->hasGps) {
        gc->DrawText(m_info ? "No GPS data in this activity" : "No activity", margin, margin);
        return;
    }

    // Bounds of the whole track, equirectangular projection.
    double minLat = 1e9, maxLat = -1e9, minLon = 1e9, maxLon = -1e9;

    for (const auto& s : m_info->samples) {
        if (std::isnan(s.lat)) continue;
        minLat = std::min(minLat, s.lat);
        maxLat = std::max(maxLat, s.lat);
        minLon = std::min(minLon, s.lon);
        maxLon = std::max(maxLon, s.lon);
    }

    double midLat = (minLat + maxLat) / 2.0;
    double kx = std::cos(midLat * M_PI / 180.0);
    double width = std::max((maxLon - minLon) * kx, 1e-7);
    double height = std::max(maxLat - minLat, 1e-7);
    double availW = std::max(10, size.GetWidth() - 2 * margin);
    double availH = std::max(10, size.GetHeight() - 2 * margin);
    double scale = std::min(availW / width, availH / height);
    double offX = margin + (availW - width * scale) / 2.0;
    double offY = margin + (availH - height * scale) / 2.0;

    auto px = [&](const darauble::ShortenSample& s) { return offX + (s.lon - minLon) * kx * scale; };
    auto py = [&](const darauble::ShortenSample& s) { return offY + (maxLat - s.lat) * scale; };

    auto stroke = [&](bool kept, const wxPen& pen) {
        wxGraphicsPath path = gc->CreatePath();
        bool open = false;

        for (const auto& s : m_info->samples) {
            bool in = s.t >= m_start && s.t <= m_end;

            if (std::isnan(s.lat) || in != kept) {
                open = false;
                continue;
            }

            if (!open) {
                path.MoveToPoint(px(s), py(s));
                open = true;
            } else {
                path.AddLineToPoint(px(s), py(s));
            }
        }

        gc->SetPen(pen);
        gc->StrokePath(path);
    };

    // The removed part first, the kept part on top.
    stroke(false, wxPen(wxColour(170, 170, 170), std::max(1, FromDIP(1)), wxPENSTYLE_DOT));
    stroke(true, wxPen(LINE_COLOR, std::max(2, FromDIP(2))));

    // Start and end of the remaining track.
    const darauble::ShortenSample* first = nullptr;
    const darauble::ShortenSample* last = nullptr;

    for (const auto& s : m_info->samples) {
        if (std::isnan(s.lat) || s.t < m_start || s.t > m_end) continue;
        if (!first) first = &s;
        last = &s;
    }

    double r = FromDIP(4);

    gc->SetPen(*wxWHITE_PEN);

    if (first) {
        gc->SetBrush(wxBrush(wxColour(40, 160, 60)));
        gc->DrawEllipse(px(*first) - r, py(*first) - r, 2 * r, 2 * r);
    }

    if (last) {
        gc->SetBrush(wxBrush(MARKER_COLOR));
        gc->DrawEllipse(px(*last) - r, py(*last) - r, 2 * r, 2 * r);
    }
}
