#pragma once

#include <wx/wx.h>
#include <wx/image.h>
#include <vector>
#include "../GPSTypes.hpp"

class ShareImagePanel : public wxPanel
{
public:
    enum CropPreset {
        CROP_ORIGINAL = 0,
        CROP_SQUARE = 1,
        CROP_FREE = 2
    };

    enum MetadataDragUnit {
        META_DRAG_NONE = 0,
        META_DRAG_HEADER,   // Sport icon + name + date
        META_DRAG_METRICS   // All metrics block
    };

    ShareImagePanel(wxWindow* parent);

    bool LoadImage(const wxString& filepath);
    void ClearImage();
    void DrawGPSTrack(const std::vector<GPSPoint>& track, double scale = 1.0,
                      const wxColour& color = *wxWHITE, double transparency = 1.0,
                      int thickness = 5);
    bool SaveCompositeImage(const wxString& filepath);

    // Crop controls
    void SetCropEnabled(bool enabled);
    void SetCropPreset(CropPreset preset);
    wxRect GetCropRectangle() const; // Returns crop rect in original image coordinates

    // Metadata overlay controls
    void SetMetadataEnabled(bool enabled);
    void SetMetadataLayout(int layout); // 0=Left, 1=Right, 2=Bottom Center
    void SetMetadataFontSize(double fontSize); // Percentage of image width (0.5-10%)
    void SetMetadataColor(const wxColour& color);
    void SetMetadata(const wxString& name, const wxString& date, const wxString& sportIcon);
    void SetMetrics(bool distanceEnabled, const wxString& distanceValue, const wxString& distanceLabel,
                    bool timeEnabled, const wxString& timeValue, const wxString& timeLabel,
                    bool speedEnabled, const wxString& speedValue, const wxString& speedLabel,
                    bool paceEnabled, const wxString& paceValue, const wxString& paceLabel,
                    bool heartRateEnabled, const wxString& heartRateValue, const wxString& heartRateLabel,
                    bool ascentEnabled, const wxString& ascentValue, const wxString& ascentLabel,
                    bool descentEnabled, const wxString& descentValue, const wxString& descentLabel);

protected:
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void OnLeftDown(wxMouseEvent& event);
    void OnLeftUp(wxMouseEvent& event);
    void OnMouseMove(wxMouseEvent& event);

private:
    enum DragMode {
        DRAG_NONE = 0,
        DRAG_MOVE,
        DRAG_TOP_LEFT,
        DRAG_TOP,
        DRAG_TOP_RIGHT,
        DRAG_RIGHT,
        DRAG_BOTTOM_RIGHT,
        DRAG_BOTTOM,
        DRAG_BOTTOM_LEFT,
        DRAG_LEFT
    };

    void RescaleImage();
    void DrawTrackOnImage(double scale, const wxColour& color, double transparency, int thickness);

    // Convert GPS coordinates to image pixel coordinates (for display)
    wxPoint GPSToImageCoords(double lat, double lon, double scale) const;

    // Draw track on a bitmap at any resolution
    wxBitmap DrawTrackOnBitmap(const wxSize& targetSize, double scale,
                               const wxColour& color, double transparency, int thicknessPx) const;

    // Crop helpers
    void InitializeCropRect();
    void DrawCropOverlay(wxDC& dc);
    DragMode GetDragModeAtPosition(const wxPoint& pos) const;
    wxCursor GetCursorForDragMode(DragMode mode) const;
    void ApplyDrag(const wxPoint& delta);
    void ConstrainCropRect();

    // Metadata overlay helpers
    void DrawMetadataOverlay(wxDC& dc);
    void DrawMetadataOnBitmap(wxBitmap& bitmap, const wxSize& bitmapSize);

    // Metadata hit testing helpers
    MetadataDragUnit GetMetadataUnitAtPosition(const wxPoint& pos) const;

    wxImage m_originalImage;
    wxBitmap m_displayBitmap;
    wxBitmap m_trackOverlayBitmap;
    bool m_hasImage;
    bool m_hasTrack;

    // GPS track data
    std::vector<GPSPoint> m_gpsTrack;
    BoundingBox m_boundingBox;

    // Track drawing settings (stored for redraws)
    double m_trackScale = 1.0;
    wxColour m_trackColor = *wxWHITE;
    double m_trackTransparency = 1.0;
    int m_trackThickness = 5; // pixels at original resolution

    // Track dragging state
    bool m_isDragging = false;
    wxPoint m_lastMousePos;
    wxPoint m_trackOffset{0, 0};

    // Crop state
    bool m_cropEnabled = false;
    CropPreset m_cropPreset = CROP_ORIGINAL;
    wxRect m_cropRect; // Crop rectangle in display bitmap coordinates
    DragMode m_cropDragMode = DRAG_NONE;
    wxPoint m_cropDragStart;
    wxRect m_cropRectBeforeDrag;

    // Metadata overlay state
    bool m_metadataEnabled = false;
    int m_metadataLayout = 0; // 0=Left, 1=Right, 2=Bottom Center
    double m_metadataFontSize = 2.5; // Percentage of original image width (0.5-10%)
    wxColour m_metadataColor = *wxWHITE;
    wxString m_activityName;
    wxString m_activityDate;
    wxString m_sportIcon;

    // Metric state
    bool m_distanceEnabled = false;
    wxString m_distanceValue;
    wxString m_distanceLabel;
    bool m_timeEnabled = false;
    wxString m_timeValue;
    wxString m_timeLabel;
    bool m_speedEnabled = false;
    wxString m_speedValue;
    wxString m_speedLabel;
    bool m_paceEnabled = false;
    wxString m_paceValue;
    wxString m_paceLabel;
    bool m_heartRateEnabled = false;
    wxString m_heartRateValue;
    wxString m_heartRateLabel;
    bool m_ascentEnabled = false;
    wxString m_ascentValue;
    wxString m_ascentLabel;
    bool m_descentEnabled = false;
    wxString m_descentValue;
    wxString m_descentLabel;

    // Metadata dragging state
    MetadataDragUnit m_metadataDragUnit = META_DRAG_NONE;
    wxPoint m_headerOffset{0, 0};        // Offset for header unit
    wxPoint m_metricsOffset{0, 0};       // Offset for metrics unit
    wxPoint m_metadataDragStart;         // Mouse position when drag started
    wxPoint m_metadataOffsetBeforeDrag;  // Original offset before current drag

    // Cached bounding boxes (updated during draw, used for hit testing)
    wxRect m_headerBoundingBox;          // In panel coordinates
    wxRect m_metricsBoundingBox;         // In panel coordinates

    wxDECLARE_EVENT_TABLE();
};
