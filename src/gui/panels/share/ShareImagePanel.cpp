#include "ShareImagePanel.hpp"
#include "../../utils/DataDirectoryResolver.hpp"
#include <wx/dcclient.h>
#include <cmath>

wxBEGIN_EVENT_TABLE(ShareImagePanel, wxPanel)
    EVT_PAINT(ShareImagePanel::OnPaint)
    EVT_SIZE(ShareImagePanel::OnSize)
    EVT_LEFT_DOWN(ShareImagePanel::OnLeftDown)
    EVT_LEFT_UP(ShareImagePanel::OnLeftUp)
    EVT_MOTION(ShareImagePanel::OnMouseMove)
wxEND_EVENT_TABLE()


ShareImagePanel::ShareImagePanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY), m_hasImage(false), m_hasTrack(false)
{
    SetBackgroundColour(*wxWHITE);
    SetMinSize(FromDIP(wxSize(200, 200)));
}

bool ShareImagePanel::LoadImage(const wxString& filepath)
{
    m_originalImage.LoadFile(filepath);

    if (!m_originalImage.IsOk())
    {
        m_hasImage = false;
        Refresh();
        return false;
    }

    m_hasImage = true;
    RescaleImage();

    // Initialize crop rect if crop is enabled
    if (m_cropEnabled) {
        InitializeCropRect();
    }

    return true;
}

void ShareImagePanel::ClearImage()
{
    m_hasImage = false;
    m_hasTrack = false;
    m_originalImage = wxImage();
    m_displayBitmap = wxBitmap();
    m_trackOverlayBitmap = wxBitmap();
    m_gpsTrack.clear();
    Refresh();
}

void ShareImagePanel::DrawGPSTrack(const std::vector<GPSPoint>& track, double scale,
                              const wxColour& color, double transparency, int thickness)
{
    if (track.empty() || !m_hasImage) {
        return;
    }

    m_gpsTrack = track;
    m_hasTrack = true;

    // Calculate bounding box
    m_boundingBox = BoundingBox();
    for (const auto& point : m_gpsTrack) {
        m_boundingBox.extend(point.latitude, point.longitude);
    }

    // Store track settings
    m_trackScale = scale;
    m_trackColor = color;
    m_trackTransparency = transparency;
    m_trackThickness = thickness;

    // Redraw with the track
    DrawTrackOnImage(scale, color, transparency, thickness);
    Refresh();
}

void ShareImagePanel::OnPaint(wxPaintEvent& WXUNUSED(event))
{
    wxPaintDC dc(this);

    if (!m_hasImage || !m_displayBitmap.IsOk())
    {
        // Draw placeholder text
        dc.SetTextForeground(*wxBLACK);
        dc.SetFont(wxFont(FromDIP(12), wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));

        wxString text = "No image loaded. Click 'Browse Image...' to load an image.";
        wxSize textSize = dc.GetTextExtent(text);
        wxSize panelSize = GetSize();

        int x = (panelSize.x - textSize.x) / 2;
        int y = (panelSize.y - textSize.y) / 2;

        dc.DrawText(text, wxPoint(x, y));
        return;
    }

    // Draw the image centered
    wxSize panelSize = GetSize();
    wxSize bitmapSize = m_displayBitmap.GetSize();

    int x = (panelSize.x - bitmapSize.x) / 2;
    int y = (panelSize.y - bitmapSize.y) / 2;

    // Draw the base image
    dc.DrawBitmap(m_displayBitmap, x, y, false);

    // Draw the track overlay if available
    if (m_hasTrack && m_trackOverlayBitmap.IsOk()) {
        dc.DrawBitmap(m_trackOverlayBitmap, x, y, true); // Use transparency
    }

    // Draw crop overlay if enabled
    if (m_cropEnabled) {
        DrawCropOverlay(dc);
    }

    // Draw metadata overlay if enabled
    if (m_metadataEnabled) {
        DrawMetadataOverlay(dc);
    }
}

void ShareImagePanel::OnSize(wxSizeEvent& event)
{
    if (m_hasImage)
    {
        RescaleImage();
        // Redraw track if we have one
        if (m_hasTrack) {
            DrawTrackOnImage(m_trackScale, m_trackColor, m_trackTransparency, m_trackThickness);
        }
    }

    Refresh();
    event.Skip();
}

void ShareImagePanel::RescaleImage()
{
    if (!m_hasImage || !m_originalImage.IsOk())
        return;

    wxSize panelSize = GetSize();
    wxSize imageSize(m_originalImage.GetWidth(), m_originalImage.GetHeight());

    // Calculate scaling factor to fit image in panel while maintaining aspect ratio
    double scaleX = static_cast<double>(panelSize.x) / imageSize.x;
    double scaleY = static_cast<double>(panelSize.y) / imageSize.y;
    double scale = std::min(scaleX, scaleY);

    // Don't upscale images, only downscale if necessary
    scale = std::min(scale, 1.0);

    int newWidth = static_cast<int>(imageSize.x * scale);
    int newHeight = static_cast<int>(imageSize.y * scale);

    wxImage scaledImage = m_originalImage.Scale(newWidth, newHeight, wxIMAGE_QUALITY_HIGH);
    m_displayBitmap = wxBitmap(scaledImage);

    Refresh();
}

wxPoint ShareImagePanel::GPSToImageCoords(double lat, double lon, double scale) const
{
    if (!m_hasImage || m_gpsTrack.empty()) {
        return wxPoint(0, 0);
    }

    // Get the track bounding box
    if (!m_boundingBox.isValid()) {
        return wxPoint(0, 0);
    }

    // Get image dimensions
    wxSize imageSize = m_displayBitmap.GetSize();

    // Calculate real-world dimensions of the track
    double latRange = m_boundingBox.max_lat - m_boundingBox.min_lat; // degrees
    double lonRange = m_boundingBox.max_lon - m_boundingBox.min_lon;  // degrees

    // Calculate center of track
    double centerLat = (m_boundingBox.min_lat + m_boundingBox.max_lat) / 2.0;

    // Convert lat/lon degrees to approximate meters at the track's center latitude
    // At latitude φ, 1 degree longitude = cos(φ) * 111320 meters
    // At any latitude, 1 degree latitude = 111320 meters
    double latCenterRad = centerLat * M_PI / 180.0;
    double metersPerDegreeLat = 111320.0;
    double metersPerDegreeLon = 111320.0 * std::cos(latCenterRad);

    // Track dimensions in meters
    double trackWidthMeters = lonRange * metersPerDegreeLon;
    double trackHeightMeters = latRange * metersPerDegreeLat;

    // Calculate scale factor to fit track in image while preserving proportions
    double scaleX = imageSize.x / trackWidthMeters;
    double scaleY = imageSize.y / trackHeightMeters;

    // Use the smaller scale to ensure track fits entirely in image
    // At 100% user scale, track should reach image edges
    double baseScale = std::min(scaleX, scaleY); // Full scale for 100%
    double finalScale = baseScale * scale; // Apply user's scale setting

    // Calculate track size in pixels
    double trackPixelWidth = trackWidthMeters * finalScale;
    double trackPixelHeight = trackHeightMeters * finalScale;

    // Calculate offset to center the track in the image
    double offsetX = (imageSize.x - trackPixelWidth) / 2.0;
    double offsetY = (imageSize.y - trackPixelHeight) / 2.0;

    // Convert GPS coordinates to track-relative coordinates
    double relativeX = (lon - m_boundingBox.min_lon) / lonRange;
    double relativeY = (m_boundingBox.max_lat - lat) / latRange; // Flip Y axis for image coordinates

    // Convert to image pixels and apply track offset
    int imageX = static_cast<int>(offsetX + relativeX * trackPixelWidth) + m_trackOffset.x;
    int imageY = static_cast<int>(offsetY + relativeY * trackPixelHeight) + m_trackOffset.y;

    // Clamp to image bounds
    imageX = std::max(0, std::min(imageSize.x - 1, imageX));
    imageY = std::max(0, std::min(imageSize.y - 1, imageY));

    return wxPoint(imageX, imageY);
}

void ShareImagePanel::DrawTrackOnImage(double scale, const wxColour& color, double transparency, int thickness)
{
    if (!m_hasImage || !m_hasTrack || m_gpsTrack.empty()) {
        return;
    }

    // Optimize track for current image resolution
    wxSize imageSize = m_displayBitmap.GetSize();
    wxSize originalSize(m_originalImage.GetWidth(), m_originalImage.GetHeight());
    std::vector<GPSPoint> optimizedTrack;

    // Simple optimization: skip points that are too close together
    const double minPixelDistance = 1.0; // Minimum distance between points in pixels
    wxPoint lastPoint(-1000, -1000); // Initialize far away

    for (const auto& gpsPoint : m_gpsTrack) {
        wxPoint imagePoint = GPSToImageCoords(gpsPoint.latitude, gpsPoint.longitude, scale);

        // Calculate distance from last point
        double dx = imagePoint.x - lastPoint.x;
        double dy = imagePoint.y - lastPoint.y;
        double distance = std::sqrt(dx * dx + dy * dy);

        if (distance >= minPixelDistance) {
            optimizedTrack.push_back(gpsPoint);
            lastPoint = imagePoint;
        }
    }

    if (optimizedTrack.empty()) {
        return;
    }

    // Create a transparent bitmap for the track overlay
    wxBitmap overlayBitmap(imageSize.x, imageSize.y, 32); // 32-bit for alpha
    wxMemoryDC memDC(overlayBitmap);

    // Clear with transparent background
    memDC.SetBackground(*wxTRANSPARENT_BRUSH);
    memDC.Clear();

    // Scale thickness from original resolution to display resolution
    // thickness is in pixels at original resolution
    double scaleFactor = static_cast<double>(imageSize.x) / originalSize.x;
    int actualThickness = std::max(1, static_cast<int>(thickness * scaleFactor));

    // Create color with transparency
    wxColour trackColor = color;
    if (transparency < 1.0) {
        unsigned char alpha = static_cast<unsigned char>(255 * transparency);
        trackColor = wxColour(color.Red(), color.Green(), color.Blue(), alpha);
    }

    // Set up pen for drawing the track
    wxPen trackPen(trackColor, actualThickness, wxPENSTYLE_SOLID);
    memDC.SetPen(trackPen);

    // Convert GPS points to image coordinates and draw lines
    std::vector<wxPoint> imagePoints;
    imagePoints.reserve(optimizedTrack.size());

    for (const auto& gpsPoint : optimizedTrack) {
        wxPoint imagePoint = GPSToImageCoords(gpsPoint.latitude, gpsPoint.longitude, scale);
        imagePoints.push_back(imagePoint);
    }

    // Draw the track as connected lines
    if (imagePoints.size() >= 2) {
        for (size_t i = 1; i < imagePoints.size(); ++i) {
            memDC.DrawLine(imagePoints[i-1], imagePoints[i]);
        }
    }

    // Store the overlay bitmap
    memDC.SelectObject(wxNullBitmap);
    m_trackOverlayBitmap = overlayBitmap;
}

void ShareImagePanel::OnLeftDown(wxMouseEvent& event)
{
    wxPoint pos = event.GetPosition();

    // Check modifier keys
    bool shiftHeld = event.ShiftDown();
    bool ctrlHeld = event.ControlDown();

    // Prioritize crop interaction when crop is enabled (unless SHIFT is held)
    if (m_cropEnabled && m_hasImage && !shiftHeld && !ctrlHeld) {
        m_cropDragMode = GetDragModeAtPosition(pos);
        if (m_cropDragMode != DRAG_NONE) {
            m_cropDragStart = pos;
            m_cropRectBeforeDrag = m_cropRect;
            CaptureMouse();
            return;
        }
    }

    // Metadata dragging (if CTRL is held)
    if (ctrlHeld && m_metadataEnabled && m_hasImage) {
        m_metadataDragUnit = GetMetadataUnitAtPosition(pos);
        if (m_metadataDragUnit != META_DRAG_NONE) {
            m_metadataDragStart = pos;
            // Store the current offset before starting drag
            if (m_metadataDragUnit == META_DRAG_HEADER) {
                m_metadataOffsetBeforeDrag = m_headerOffset;
            } else {
                m_metadataOffsetBeforeDrag = m_metricsOffset;
            }
            CaptureMouse();
            return;
        }
    }

    // Fall back to track dragging (allow if SHIFT is held, even with crop enabled)
    if (m_hasTrack && (!m_cropEnabled || shiftHeld)) {
        m_isDragging = true;
        m_lastMousePos = pos;
        CaptureMouse();
    }
    event.Skip();
}

void ShareImagePanel::OnLeftUp(wxMouseEvent& event)
{
    if (m_cropDragMode != DRAG_NONE) {
        m_cropDragMode = DRAG_NONE;
        if (HasCapture()) {
            ReleaseMouse();
        }
        Refresh();
    } else if (m_metadataDragUnit != META_DRAG_NONE) {
        m_metadataDragUnit = META_DRAG_NONE;
        if (HasCapture()) {
            ReleaseMouse();
        }
        Refresh();
    } else if (m_isDragging) {
        m_isDragging = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
    }
    event.Skip();
}

void ShareImagePanel::OnMouseMove(wxMouseEvent& event)
{
    wxPoint pos = event.GetPosition();

    // Handle crop dragging
    if (m_cropDragMode != DRAG_NONE && event.Dragging()) {
        wxPoint delta = pos - m_cropDragStart;
        ApplyDrag(delta);
        Refresh();
        return;
    }

    // Handle metadata dragging
    if (m_metadataDragUnit != META_DRAG_NONE && event.Dragging()) {
        wxPoint delta = pos - m_metadataDragStart;
        wxPoint newOffset = m_metadataOffsetBeforeDrag + delta;

        // Apply to the appropriate offset
        if (m_metadataDragUnit == META_DRAG_HEADER) {
            m_headerOffset = newOffset;
        } else {
            m_metricsOffset = newOffset;
        }

        Refresh();
        return;
    }

    // Handle track dragging
    if (m_isDragging && event.Dragging()) {
        wxPoint currentPos = pos;
        wxPoint delta = currentPos - m_lastMousePos;

        m_trackOffset += delta;
        m_lastMousePos = currentPos;

        // Redraw track with new offset
        DrawTrackOnImage(m_trackScale, m_trackColor, m_trackTransparency, m_trackThickness);
        Refresh();
        return;
    }

    // Update cursor based on position and modifier keys
    bool ctrlHeld = event.ControlDown();
    bool shiftHeld = event.ShiftDown();

    if (m_cropEnabled && m_hasImage && !shiftHeld && !ctrlHeld) {
        // Crop cursor feedback
        DragMode mode = GetDragModeAtPosition(pos);
        SetCursor(GetCursorForDragMode(mode));
    } else if (ctrlHeld && m_metadataEnabled && m_hasImage) {
        // Metadata cursor feedback when CTRL is held
        MetadataDragUnit unit = GetMetadataUnitAtPosition(pos);
        if (unit != META_DRAG_NONE) {
            SetCursor(wxCursor(wxCURSOR_HAND));
        } else {
            SetCursor(wxCursor(wxCURSOR_ARROW));
        }
    } else if (m_hasTrack && shiftHeld && m_cropEnabled) {
        // Show hand cursor when SHIFT is held and track can be moved
        SetCursor(wxCursor(wxCURSOR_HAND));
    } else {
        SetCursor(wxCursor(wxCURSOR_ARROW));
    }

    event.Skip();
}

bool ShareImagePanel::SaveCompositeImage(const wxString& filepath)
{
    if (!m_hasImage || !m_originalImage.IsOk()) {
        return false;
    }

    // Work with ORIGINAL full-resolution image
    wxImage compositeImage = m_originalImage.Copy();
    wxSize originalSize(compositeImage.GetWidth(), compositeImage.GetHeight());

    // Draw GPS track at ORIGINAL resolution if we have one
    if (m_hasTrack && !m_gpsTrack.empty()) {
        // Draw track at original resolution
        wxBitmap trackOverlay = DrawTrackOnBitmap(originalSize, m_trackScale,
                                                   m_trackColor, m_trackTransparency,
                                                   m_trackThickness);

        if (trackOverlay.IsOk()) {
            // Composite the track onto the image
            wxBitmap baseBitmap(compositeImage);
            wxMemoryDC memDC(baseBitmap);
            memDC.DrawBitmap(trackOverlay, 0, 0, true); // Use transparency
            memDC.SelectObject(wxNullBitmap);
            compositeImage = baseBitmap.ConvertToImage();
        }
    }

    // Draw metadata overlay at ORIGINAL resolution if enabled
    if (m_metadataEnabled) {
        wxBitmap compositeBitmap(compositeImage);
        DrawMetadataOnBitmap(compositeBitmap, originalSize);
        compositeImage = compositeBitmap.ConvertToImage();
    }

    // Apply cropping if enabled (scale crop rect from display to original coordinates)
    if (m_cropEnabled && !m_cropRect.IsEmpty() && m_displayBitmap.IsOk()) {
        wxSize displaySize = m_displayBitmap.GetSize();

        // Scale crop rectangle from display coordinates to original coordinates
        double scaleX = static_cast<double>(originalSize.x) / displaySize.x;
        double scaleY = static_cast<double>(originalSize.y) / displaySize.y;

        int cropX = static_cast<int>(m_cropRect.x * scaleX);
        int cropY = static_cast<int>(m_cropRect.y * scaleY);
        int cropWidth = static_cast<int>(m_cropRect.width * scaleX);
        int cropHeight = static_cast<int>(m_cropRect.height * scaleY);

        // Clamp to original image bounds
        cropX = std::max(0, std::min(cropX, originalSize.x - 1));
        cropY = std::max(0, std::min(cropY, originalSize.y - 1));
        cropWidth = std::min(cropWidth, originalSize.x - cropX);
        cropHeight = std::min(cropHeight, originalSize.y - cropY);

        if (cropWidth > 0 && cropHeight > 0) {
            compositeImage = compositeImage.GetSubImage(wxRect(cropX, cropY, cropWidth, cropHeight));
        }
    }

    // Determine file type from extension
    wxBitmapType imageType = wxBITMAP_TYPE_PNG; // Default to PNG
    wxString extension = filepath.AfterLast('.').Lower();

    if (extension == "jpg" || extension == "jpeg") {
        imageType = wxBITMAP_TYPE_JPEG;
    } else if (extension == "png") {
        imageType = wxBITMAP_TYPE_PNG;
    } else if (extension == "bmp") {
        imageType = wxBITMAP_TYPE_BMP;
    } else if (extension == "tiff" || extension == "tif") {
        imageType = wxBITMAP_TYPE_TIFF;
    }

    return compositeImage.SaveFile(filepath, imageType);
}

wxBitmap ShareImagePanel::DrawTrackOnBitmap(const wxSize& targetSize, double scale,
                                             const wxColour& color, double transparency,
                                             int thicknessPx) const
{
    if (m_gpsTrack.empty() || !m_boundingBox.isValid()) {
        return wxBitmap();
    }

    // Create a transparent bitmap for the track
    wxBitmap trackBitmap(targetSize.x, targetSize.y, 32); // 32-bit for alpha
    wxMemoryDC memDC(trackBitmap);

    // Clear with transparent background
    memDC.SetBackground(*wxTRANSPARENT_BRUSH);
    memDC.Clear();

    // Create color with transparency
    wxColour trackColor = color;
    if (transparency < 1.0) {
        unsigned char alpha = static_cast<unsigned char>(255 * transparency);
        trackColor = wxColour(color.Red(), color.Green(), color.Blue(), alpha);
    }

    // Set up pen with the exact thickness requested
    wxPen trackPen(trackColor, std::max(1, thicknessPx), wxPENSTYLE_SOLID);
    memDC.SetPen(trackPen);

    // Calculate GPS track layout at target resolution
    double latRange = m_boundingBox.max_lat - m_boundingBox.min_lat;
    double lonRange = m_boundingBox.max_lon - m_boundingBox.min_lon;
    double centerLat = (m_boundingBox.min_lat + m_boundingBox.max_lat) / 2.0;

    // Convert degrees to meters
    double latCenterRad = centerLat * M_PI / 180.0;
    double metersPerDegreeLat = 111320.0;
    double metersPerDegreeLon = 111320.0 * std::cos(latCenterRad);

    double trackWidthMeters = lonRange * metersPerDegreeLon;
    double trackHeightMeters = latRange * metersPerDegreeLat;

    // Calculate scale to fit track in target size
    double scaleX = targetSize.x / trackWidthMeters;
    double scaleY = targetSize.y / trackHeightMeters;
    double baseScale = std::min(scaleX, scaleY);
    double finalScale = baseScale * scale;

    // Calculate track dimensions in pixels
    double trackPixelWidth = trackWidthMeters * finalScale;
    double trackPixelHeight = trackHeightMeters * finalScale;

    // Calculate offset to center the track
    double offsetX = (targetSize.x - trackPixelWidth) / 2.0;
    double offsetY = (targetSize.y - trackPixelHeight) / 2.0;

    // Calculate scale factors for track offset (display to export resolution)
    wxSize displaySize = m_displayBitmap.GetSize();
    double offsetScaleX = (displaySize.x > 0) ? static_cast<double>(targetSize.x) / displaySize.x : 1.0;
    double offsetScaleY = (displaySize.y > 0) ? static_cast<double>(targetSize.y) / displaySize.y : 1.0;
    int scaledTrackOffsetX = static_cast<int>(m_trackOffset.x * offsetScaleX);
    int scaledTrackOffsetY = static_cast<int>(m_trackOffset.y * offsetScaleY);

    // Convert GPS points to image coordinates and draw
    std::vector<wxPoint> imagePoints;
    imagePoints.reserve(m_gpsTrack.size());

    for (const auto& gpsPoint : m_gpsTrack) {
        // Convert GPS to track-relative coordinates
        double relativeX = (gpsPoint.longitude - m_boundingBox.min_lon) / lonRange;
        double relativeY = (m_boundingBox.max_lat - gpsPoint.latitude) / latRange;

        // Convert to image pixels with scaled offset
        int imageX = static_cast<int>(offsetX + relativeX * trackPixelWidth) + scaledTrackOffsetX;
        int imageY = static_cast<int>(offsetY + relativeY * trackPixelHeight) + scaledTrackOffsetY;

        // Clamp to bounds
        imageX = std::max(0, std::min(targetSize.x - 1, imageX));
        imageY = std::max(0, std::min(targetSize.y - 1, imageY));

        imagePoints.push_back(wxPoint(imageX, imageY));
    }

    // Draw the track as connected lines
    if (imagePoints.size() >= 2) {
        for (size_t i = 1; i < imagePoints.size(); ++i) {
            memDC.DrawLine(imagePoints[i-1], imagePoints[i]);
        }
    }

    memDC.SelectObject(wxNullBitmap);
    return trackBitmap;
}

// ================== Crop Functionality ==================

void ShareImagePanel::SetCropEnabled(bool enabled)
{
    m_cropEnabled = enabled;

    if (enabled && m_hasImage) {
        InitializeCropRect();
    }

    Refresh();
}

void ShareImagePanel::SetCropPreset(CropPreset preset)
{
    m_cropPreset = preset;

    if (m_cropEnabled && m_hasImage) {
        InitializeCropRect();
        Refresh();
    }
}

void ShareImagePanel::InitializeCropRect()
{
    if (!m_hasImage || !m_displayBitmap.IsOk()) {
        return;
    }

    wxSize imageSize = m_displayBitmap.GetSize();
    int width = imageSize.x;
    int height = imageSize.y;

    switch (m_cropPreset) {
        case CROP_ORIGINAL: {
            // Use full image size (original aspect ratio)
            m_cropRect = wxRect(0, 0, width, height);
            break;
        }
        case CROP_SQUARE: {
            // Square crop - use smaller dimension
            int size = std::min(width, height);
            int x = (width - size) / 2;
            int y = (height - size) / 2;
            m_cropRect = wxRect(x, y, size, size);
            break;
        }
        case CROP_FREE: {
            // Free aspect ratio - start with 80% of image
            int cropWidth = width * 0.8;
            int cropHeight = height * 0.8;
            int x = (width - cropWidth) / 2;
            int y = (height - cropHeight) / 2;
            m_cropRect = wxRect(x, y, cropWidth, cropHeight);
            break;
        }
    }
}

wxRect ShareImagePanel::GetCropRectangle() const
{
    if (!m_cropEnabled || !m_hasImage || !m_displayBitmap.IsOk()) {
        // Return full original image size
        if (m_originalImage.IsOk()) {
            return wxRect(0, 0, m_originalImage.GetWidth(), m_originalImage.GetHeight());
        }
        return wxRect(0, 0, 0, 0);
    }

    // Convert crop rect from display coordinates to original image coordinates
    wxSize displaySize = m_displayBitmap.GetSize();
    wxSize originalSize(m_originalImage.GetWidth(), m_originalImage.GetHeight());

    double scaleX = static_cast<double>(originalSize.x) / displaySize.x;
    double scaleY = static_cast<double>(originalSize.y) / displaySize.y;

    int origX = static_cast<int>(m_cropRect.x * scaleX);
    int origY = static_cast<int>(m_cropRect.y * scaleY);
    int origWidth = static_cast<int>(m_cropRect.width * scaleX);
    int origHeight = static_cast<int>(m_cropRect.height * scaleY);

    // Clamp to original image bounds
    origX = std::max(0, origX);
    origY = std::max(0, origY);
    origWidth = std::min(originalSize.x - origX, origWidth);
    origHeight = std::min(originalSize.y - origY, origHeight);

    return wxRect(origX, origY, origWidth, origHeight);
}

ShareImagePanel::DragMode ShareImagePanel::GetDragModeAtPosition(const wxPoint& pos) const
{
    if (!m_cropEnabled || m_cropRect.IsEmpty() || !m_displayBitmap.IsOk()) {
        return DRAG_NONE;
    }

    // Transform crop rect from bitmap coordinates to panel coordinates
    wxSize panelSize = GetSize();
    wxSize bitmapSize = m_displayBitmap.GetSize();
    int offsetX = (panelSize.x - bitmapSize.x) / 2;
    int offsetY = (panelSize.y - bitmapSize.y) / 2;

    wxRect panelCropRect = m_cropRect;
    panelCropRect.x += offsetX;
    panelCropRect.y += offsetY;

    const int hitMargin = FromDIP(12); // Increased hit margin for better detection
    const int cornerSize = FromDIP(20); // Larger corner hit zones

    // Expand crop rect by hit margin to detect positions slightly outside
    wxRect expandedRect = panelCropRect;
    expandedRect.Inflate(hitMargin);

    // If position is too far outside, no drag mode
    if (!expandedRect.Contains(pos)) {
        return DRAG_NONE;
    }

    // Check corners first with dedicated rectangular zones
    wxRect topLeftCorner(panelCropRect.GetLeft() - hitMargin,
                         panelCropRect.GetTop() - hitMargin,
                         cornerSize, cornerSize);
    wxRect topRightCorner(panelCropRect.GetRight() - cornerSize + hitMargin,
                          panelCropRect.GetTop() - hitMargin,
                          cornerSize, cornerSize);
    wxRect bottomLeftCorner(panelCropRect.GetLeft() - hitMargin,
                            panelCropRect.GetBottom() - cornerSize + hitMargin,
                            cornerSize, cornerSize);
    wxRect bottomRightCorner(panelCropRect.GetRight() - cornerSize + hitMargin,
                             panelCropRect.GetBottom() - cornerSize + hitMargin,
                             cornerSize, cornerSize);

    if (topLeftCorner.Contains(pos)) return DRAG_TOP_LEFT;
    if (topRightCorner.Contains(pos)) return DRAG_TOP_RIGHT;
    if (bottomLeftCorner.Contains(pos)) return DRAG_BOTTOM_LEFT;
    if (bottomRightCorner.Contains(pos)) return DRAG_BOTTOM_RIGHT;

    // Check edges with expanded detection area
    bool nearLeft = pos.x >= (panelCropRect.GetLeft() - hitMargin) &&
                    pos.x <= (panelCropRect.GetLeft() + hitMargin);
    bool nearRight = pos.x >= (panelCropRect.GetRight() - hitMargin) &&
                     pos.x <= (panelCropRect.GetRight() + hitMargin);
    bool nearTop = pos.y >= (panelCropRect.GetTop() - hitMargin) &&
                   pos.y <= (panelCropRect.GetTop() + hitMargin);
    bool nearBottom = pos.y >= (panelCropRect.GetBottom() - hitMargin) &&
                      pos.y <= (panelCropRect.GetBottom() + hitMargin);

    bool inHorizontalRange = pos.x >= panelCropRect.GetLeft() && pos.x <= panelCropRect.GetRight();
    bool inVerticalRange = pos.y >= panelCropRect.GetTop() && pos.y <= panelCropRect.GetBottom();

    // Check edges
    if (nearTop && inHorizontalRange) return DRAG_TOP;
    if (nearBottom && inHorizontalRange) return DRAG_BOTTOM;
    if (nearLeft && inVerticalRange) return DRAG_LEFT;
    if (nearRight && inVerticalRange) return DRAG_RIGHT;

    // Check inside
    if (panelCropRect.Contains(pos)) return DRAG_MOVE;

    return DRAG_NONE;
}

wxCursor ShareImagePanel::GetCursorForDragMode(DragMode mode) const
{
    switch (mode) {
        case DRAG_MOVE:
            return wxCursor(wxCURSOR_SIZING);
        case DRAG_TOP_LEFT:
        case DRAG_BOTTOM_RIGHT:
            return wxCursor(wxCURSOR_SIZENWSE);
        case DRAG_TOP_RIGHT:
        case DRAG_BOTTOM_LEFT:
            return wxCursor(wxCURSOR_SIZENESW);
        case DRAG_TOP:
        case DRAG_BOTTOM:
            return wxCursor(wxCURSOR_SIZENS);
        case DRAG_LEFT:
        case DRAG_RIGHT:
            return wxCursor(wxCURSOR_SIZEWE);
        default:
            return wxCursor(wxCURSOR_ARROW);
    }
}

void ShareImagePanel::ApplyDrag(const wxPoint& delta)
{
    wxRect newRect = m_cropRectBeforeDrag;

    switch (m_cropDragMode) {
        case DRAG_MOVE:
            newRect.x += delta.x;
            newRect.y += delta.y;
            break;

        case DRAG_TOP_LEFT:
            newRect.x += delta.x;
            newRect.y += delta.y;
            newRect.width -= delta.x;
            newRect.height -= delta.y;
            break;

        case DRAG_TOP:
            newRect.y += delta.y;
            newRect.height -= delta.y;
            break;

        case DRAG_TOP_RIGHT:
            newRect.y += delta.y;
            newRect.width += delta.x;
            newRect.height -= delta.y;
            break;

        case DRAG_RIGHT:
            newRect.width += delta.x;
            break;

        case DRAG_BOTTOM_RIGHT:
            newRect.width += delta.x;
            newRect.height += delta.y;
            break;

        case DRAG_BOTTOM:
            newRect.height += delta.y;
            break;

        case DRAG_BOTTOM_LEFT:
            newRect.x += delta.x;
            newRect.width -= delta.x;
            newRect.height += delta.y;
            break;

        case DRAG_LEFT:
            newRect.x += delta.x;
            newRect.width -= delta.x;
            break;

        default:
            break;
    }

    // Enforce aspect ratio for non-free presets
    if (m_cropPreset == CROP_SQUARE && m_cropDragMode != DRAG_MOVE) {
        // For square, force 1:1 aspect ratio
        int size = std::max(newRect.width, newRect.height);
        int centerX, centerY; // Declare once for reuse

        // Adjust based on drag mode to maintain proper anchoring
        switch (m_cropDragMode) {
            case DRAG_TOP_LEFT:
                // Anchor at bottom-right corner
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetRight() - size;
                newRect.y = m_cropRectBeforeDrag.GetBottom() - size;
                break;

            case DRAG_TOP_RIGHT:
                // Anchor at bottom-left corner
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetLeft();
                newRect.y = m_cropRectBeforeDrag.GetBottom() - size;
                break;

            case DRAG_BOTTOM_LEFT:
                // Anchor at top-right corner
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetRight() - size;
                newRect.y = m_cropRectBeforeDrag.GetTop();
                break;

            case DRAG_BOTTOM_RIGHT:
                // Anchor at top-left corner
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetLeft();
                newRect.y = m_cropRectBeforeDrag.GetTop();
                break;

            case DRAG_TOP:
                // Anchor at bottom edge, expand upward and horizontally centered
                newRect.width = size;
                newRect.height = size;
                newRect.y = m_cropRectBeforeDrag.GetBottom() - size;
                // Center horizontally around original center
                centerX = m_cropRectBeforeDrag.GetLeft() + m_cropRectBeforeDrag.width / 2;
                newRect.x = centerX - size / 2;
                break;

            case DRAG_BOTTOM:
                // Anchor at top edge, expand downward and horizontally centered
                newRect.width = size;
                newRect.height = size;
                newRect.y = m_cropRectBeforeDrag.GetTop();
                // Center horizontally around original center
                centerX = m_cropRectBeforeDrag.GetLeft() + m_cropRectBeforeDrag.width / 2;
                newRect.x = centerX - size / 2;
                break;

            case DRAG_LEFT:
                // Anchor at right edge, expand leftward and vertically centered
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetRight() - size;
                // Center vertically around original center
                centerY = m_cropRectBeforeDrag.GetTop() + m_cropRectBeforeDrag.height / 2;
                newRect.y = centerY - size / 2;
                break;

            case DRAG_RIGHT:
                // Anchor at left edge, expand rightward and vertically centered
                newRect.width = size;
                newRect.height = size;
                newRect.x = m_cropRectBeforeDrag.GetLeft();
                // Center vertically around original center
                centerY = m_cropRectBeforeDrag.GetTop() + m_cropRectBeforeDrag.height / 2;
                newRect.y = centerY - size / 2;
                break;

            default:
                break;
        }
    } else if (m_cropPreset == CROP_ORIGINAL && m_cropDragMode != DRAG_MOVE && m_originalImage.IsOk()) {
        // For original preset, maintain original image aspect ratio
        double aspectRatio = static_cast<double>(m_originalImage.GetWidth()) / m_originalImage.GetHeight();
        
        if (m_cropDragMode == DRAG_LEFT || m_cropDragMode == DRAG_RIGHT) {
            newRect.height = static_cast<int>(newRect.width / aspectRatio);
        } else if (m_cropDragMode == DRAG_TOP || m_cropDragMode == DRAG_BOTTOM) {
            newRect.width = static_cast<int>(newRect.height * aspectRatio);
        } else {
            // Corner drag - maintain aspect ratio
            int width = newRect.width;
            int height = static_cast<int>(width / aspectRatio);
            
            switch (m_cropDragMode) {
                case DRAG_TOP_LEFT:
                    newRect.width = width;
                    newRect.height = height;
                    newRect.x = m_cropRectBeforeDrag.GetRight() - width;
                    newRect.y = m_cropRectBeforeDrag.GetBottom() - height;
                    break;
                default:
                    newRect.width = width;
                    newRect.height = height;
                    break;
            }
        }
    }

    m_cropRect = newRect;
    ConstrainCropRect();
}

void ShareImagePanel::ConstrainCropRect()
{
    if (!m_displayBitmap.IsOk()) {
        return;
    }

    wxSize imageSize = m_displayBitmap.GetSize();
    const int minSize = FromDIP(50); // Minimum crop size

    // Ensure minimum size
    if (m_cropRect.width < minSize) m_cropRect.width = minSize;
    if (m_cropRect.height < minSize) m_cropRect.height = minSize;

    // Constrain to image bounds
    if (m_cropRect.x < 0) m_cropRect.x = 0;
    if (m_cropRect.y < 0) m_cropRect.y = 0;

    if (m_cropRect.GetRight() > imageSize.x) {
        m_cropRect.x = imageSize.x - m_cropRect.width;
    }
    if (m_cropRect.GetBottom() > imageSize.y) {
        m_cropRect.y = imageSize.y - m_cropRect.height;
    }

    // Final clamp
    if (m_cropRect.x < 0) m_cropRect.x = 0;
    if (m_cropRect.y < 0) m_cropRect.y = 0;
    if (m_cropRect.width > imageSize.x) m_cropRect.width = imageSize.x;
    if (m_cropRect.height > imageSize.y) m_cropRect.height = imageSize.y;
}

void ShareImagePanel::DrawCropOverlay(wxDC& dc)
{
    if (!m_cropEnabled || m_cropRect.IsEmpty()) {
        return;
    }

    wxSize panelSize = GetSize();
    wxSize bitmapSize = m_displayBitmap.GetSize();
    int offsetX = (panelSize.x - bitmapSize.x) / 2;
    int offsetY = (panelSize.y - bitmapSize.y) / 2;

    // Translate crop rect to panel coordinates
    wxRect panelCropRect = m_cropRect;
    panelCropRect.x += offsetX;
    panelCropRect.y += offsetY;

    // Draw grayed-out overlay outside crop rect
    dc.SetBrush(wxBrush(wxColour(0, 0, 0, 128))); // Semi-transparent black
    dc.SetPen(*wxTRANSPARENT_PEN);

    // Top region
    if (panelCropRect.y > offsetY) {
        dc.DrawRectangle(offsetX, offsetY, bitmapSize.x, panelCropRect.y - offsetY);
    }

    // Bottom region
    if (panelCropRect.GetBottom() < offsetY + bitmapSize.y) {
        int bottomY = panelCropRect.GetBottom();
        dc.DrawRectangle(offsetX, bottomY, bitmapSize.x, offsetY + bitmapSize.y - bottomY);
    }

    // Left region
    if (panelCropRect.x > offsetX) {
        dc.DrawRectangle(offsetX, panelCropRect.y, panelCropRect.x - offsetX, panelCropRect.height);
    }

    // Right region
    if (panelCropRect.GetRight() < offsetX + bitmapSize.x) {
        int rightX = panelCropRect.GetRight();
        dc.DrawRectangle(rightX, panelCropRect.y, offsetX + bitmapSize.x - rightX, panelCropRect.height);
    }

    // Draw thick solid border
    dc.SetPen(wxPen(*wxWHITE, FromDIP(3), wxPENSTYLE_SOLID));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.DrawRectangle(panelCropRect);

    // Draw rule of thirds grid (dashed thinner lines)
    dc.SetPen(wxPen(*wxWHITE, FromDIP(1), wxPENSTYLE_SHORT_DASH));

    // Vertical lines at 1/3 and 2/3
    int third1X = panelCropRect.x + panelCropRect.width / 3;
    int third2X = panelCropRect.x + 2 * panelCropRect.width / 3;
    dc.DrawLine(third1X, panelCropRect.y, third1X, panelCropRect.GetBottom());
    dc.DrawLine(third2X, panelCropRect.y, third2X, panelCropRect.GetBottom());

    // Horizontal lines at 1/3 and 2/3
    int third1Y = panelCropRect.y + panelCropRect.height / 3;
    int third2Y = panelCropRect.y + 2 * panelCropRect.height / 3;
    dc.DrawLine(panelCropRect.x, third1Y, panelCropRect.GetRight(), third1Y);
    dc.DrawLine(panelCropRect.x, third2Y, panelCropRect.GetRight(), third2Y);
}

// ================== Metadata Overlay ==================

void ShareImagePanel::SetMetadataEnabled(bool enabled)
{
    // Reset offsets when disabling metadata
    if (!enabled) {
        m_headerOffset = wxPoint(0, 0);
        m_metricsOffset = wxPoint(0, 0);
    }
    m_metadataEnabled = enabled;
}

void ShareImagePanel::SetMetadataLayout(int layout)
{
    // Reset offsets when layout changes
    if (m_metadataLayout != layout) {
        m_headerOffset = wxPoint(0, 0);
        m_metricsOffset = wxPoint(0, 0);
    }
    m_metadataLayout = layout;
}

void ShareImagePanel::SetMetadataFontSize(double fontSize)
{
    m_metadataFontSize = fontSize;
}

void ShareImagePanel::SetMetadataColor(const wxColour& color)
{
    m_metadataColor = color;
}

void ShareImagePanel::SetMetadata(const wxString& name, const wxString& date, const wxString& sportIcon)
{
    m_activityName = name;
    m_activityDate = date;
    m_sportIcon = sportIcon;
}

void ShareImagePanel::SetMetrics(bool distanceEnabled, const wxString& distanceValue, const wxString& distanceLabel,
                                  bool timeEnabled, const wxString& timeValue, const wxString& timeLabel,
                                  bool speedEnabled, const wxString& speedValue, const wxString& speedLabel,
                                  bool paceEnabled, const wxString& paceValue, const wxString& paceLabel,
                                  bool heartRateEnabled, const wxString& heartRateValue, const wxString& heartRateLabel,
                                  bool ascentEnabled, const wxString& ascentValue, const wxString& ascentLabel,
                                  bool descentEnabled, const wxString& descentValue, const wxString& descentLabel)
{
    m_distanceEnabled = distanceEnabled;
    m_distanceValue = distanceValue;
    m_distanceLabel = distanceLabel;
    m_timeEnabled = timeEnabled;
    m_timeValue = timeValue;
    m_timeLabel = timeLabel;
    m_speedEnabled = speedEnabled;
    m_speedValue = speedValue;
    m_speedLabel = speedLabel;
    m_paceEnabled = paceEnabled;
    m_paceValue = paceValue;
    m_paceLabel = paceLabel;
    m_heartRateEnabled = heartRateEnabled;
    m_heartRateValue = heartRateValue;
    m_heartRateLabel = heartRateLabel;
    m_ascentEnabled = ascentEnabled;
    m_ascentValue = ascentValue;
    m_ascentLabel = ascentLabel;
    m_descentEnabled = descentEnabled;
    m_descentValue = descentValue;
    m_descentLabel = descentLabel;
}

void ShareImagePanel::DrawMetadataOverlay(wxDC& dc)
{
    if (!m_metadataEnabled || !m_displayBitmap.IsOk()) {
        return;
    }

    wxSize panelSize = GetSize();
    wxSize bitmapSize = m_displayBitmap.GetSize();
    int offsetX = (panelSize.x - bitmapSize.x) / 2;
    int offsetY = (panelSize.y - bitmapSize.y) / 2;

    // Determine the drawable area (inside crop if enabled, otherwise full bitmap)
    wxRect drawableArea(offsetX, offsetY, bitmapSize.x, bitmapSize.y);
    if (m_cropEnabled && !m_cropRect.IsEmpty()) {
        drawableArea = wxRect(offsetX + m_cropRect.x, offsetY + m_cropRect.y,
                              m_cropRect.width, m_cropRect.height);
    }

    // Calculate font size as percentage of original image width
    wxSize originalSize(m_originalImage.GetWidth(), m_originalImage.GetHeight());
    double scaleFactor = static_cast<double>(bitmapSize.x) / originalSize.x;

    // m_metadataFontSize is now percentage (5-30%), calculate actual font size
    int baseFontSize = static_cast<int>((m_metadataFontSize / 100.0) * originalSize.x);
    int displayFontSize = std::max(8, static_cast<int>(baseFontSize * scaleFactor));
    int nameFontSize = static_cast<int>(displayFontSize * 1.5);
    int iconFontSize = static_cast<int>(displayFontSize * 1.8); // Icon 1.5x larger
    int dateFontSize = static_cast<int>(displayFontSize * 0.75); // Date 0.75x smaller

    // Create fonts
    wxFont nameFont = wxFont(wxFontInfo(nameFontSize).Bold().Italic());
    wxFont dateFont = wxFont(wxFontInfo(dateFontSize));

    // Load icon font
    wxFont iconFont;
    wxString iconPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!iconPath.IsEmpty() && wxFileExists(iconPath)) {
        if (wxFont::AddPrivateFont(iconPath)) {
            iconFont = wxFont(wxFontInfo(iconFontSize).FaceName("connect-icons"));
        }
    }

    dc.SetTextForeground(m_metadataColor);

    // Measure text sizes
    dc.SetFont(iconFont);
    wxSize iconExtent = dc.GetTextExtent(m_sportIcon);

    dc.SetFont(nameFont);
    wxSize nameExtent = dc.GetTextExtent(m_activityName);

    dc.SetFont(dateFont);
    wxSize dateExtent = dc.GetTextExtent(m_activityDate);

    int padding = FromDIP(20);
    int lineSpacing = FromDIP(5);

    // Calculate position based on layout
    int x, y;
    int rightEdge = drawableArea.GetRight() - padding; // For right-alignment

    if (m_metadataLayout == 0) {
        // Left layout: top-left of drawable area
        x = drawableArea.x + padding;
        y = drawableArea.y + padding;
    } else if (m_metadataLayout == 1) {
        // Right layout: top-right of drawable area (right-aligned)
        int totalWidth = iconExtent.x + FromDIP(5) + nameExtent.x;
        x = rightEdge - totalWidth;
        y = drawableArea.y + padding;
    } else {
        // Bottom center layout
        // First, count enabled metrics to calculate total height needed
        int enabledMetricsCount = 0;
        if (m_distanceEnabled && !m_distanceValue.IsEmpty()) enabledMetricsCount++;
        if (m_timeEnabled && !m_timeValue.IsEmpty()) enabledMetricsCount++;
        if (m_speedEnabled && !m_speedValue.IsEmpty()) enabledMetricsCount++;
        if (m_paceEnabled && !m_paceValue.IsEmpty()) enabledMetricsCount++;
        if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) enabledMetricsCount++;
        if (m_ascentEnabled && !m_ascentValue.IsEmpty()) enabledMetricsCount++;
        if (m_descentEnabled && !m_descentValue.IsEmpty()) enabledMetricsCount++;

        // Calculate metric row height if metrics are enabled
        int metricRowHeight = 0;
        if (enabledMetricsCount > 0) {
            int metricNumberFontSize = static_cast<int>(displayFontSize * 1.2);
            int metricLabelFontSize = static_cast<int>(displayFontSize * 0.7);
            wxFont metricNumberFont = wxFont(wxFontInfo(metricNumberFontSize).Bold());
            wxFont metricLabelFont = wxFont(wxFontInfo(metricLabelFontSize).Italic());

            dc.SetFont(metricNumberFont);
            wxSize sampleValue = dc.GetTextExtent("00:00");
            dc.SetFont(metricLabelFont);
            wxSize sampleLabel = dc.GetTextExtent("Label");
            metricRowHeight = sampleValue.y + sampleLabel.y;
        }

        // Calculate total height: title + date + metrics
        int totalHeight = nameExtent.y;
        if (!m_activityDate.IsEmpty()) {
            totalHeight += lineSpacing + dateExtent.y;
        }
        if (enabledMetricsCount > 0) {
            totalHeight += lineSpacing * 2 + metricRowHeight;
        }

        // Position from bottom with calculated height
        y = drawableArea.GetBottom() - padding - totalHeight;

        // Center the icon+name horizontally
        int totalWidth = iconExtent.x + FromDIP(5) + nameExtent.x;
        x = drawableArea.x + (drawableArea.width - totalWidth) / 2;
    }

    // Apply header offset
    x += m_headerOffset.x;
    y += m_headerOffset.y;

    // Track header bounding box
    int headerMinX = x;
    int headerMinY = y;
    int headerMaxX = x;
    int headerMaxY = y;

    // Draw sport icon
    if (!m_sportIcon.IsEmpty() && iconFont.IsOk()) {
        dc.SetFont(iconFont);
        dc.DrawText(m_sportIcon, x, y);
        headerMaxX = std::max(headerMaxX, x + iconExtent.x);
        headerMaxY = std::max(headerMaxY, y + iconExtent.y);
        x += iconExtent.x + FromDIP(5);
    }

    // Draw activity name (bold)
    dc.SetFont(nameFont);
    dc.DrawText(m_activityName, x, y);
    headerMaxX = std::max(headerMaxX, x + nameExtent.x);
    headerMaxY = std::max(headerMaxY, y + nameExtent.y);

    // Draw date on second line below name (smaller font)
    int currentY = y + nameExtent.y + lineSpacing;
    if (!m_activityDate.IsEmpty()) {
        dc.SetFont(dateFont);
        int dateX;
        if (m_metadataLayout == 0) {
            // Left layout: align with left padding
            dateX = drawableArea.x + padding + m_headerOffset.x;
        } else if (m_metadataLayout == 1) {
            // Right layout: right-align the date
            dateX = rightEdge - dateExtent.x + m_headerOffset.x;
        } else {
            // Bottom center: center the date independently
            int centerX = drawableArea.x + drawableArea.width / 2;
            dateX = centerX - dateExtent.x / 2 + m_headerOffset.x;
        }
        dc.DrawText(m_activityDate, dateX, currentY);
        headerMinX = std::min(headerMinX, dateX);
        headerMaxX = std::max(headerMaxX, dateX + dateExtent.x);
        headerMaxY = std::max(headerMaxY, currentY + dateExtent.y);
        currentY += dateExtent.y + lineSpacing;
    }

    // Store header bounding box with padding for easier hit detection
    const int hitPadding = FromDIP(5);
    m_headerBoundingBox = wxRect(headerMinX - hitPadding,
                                  headerMinY - hitPadding,
                                  headerMaxX - headerMinX + 2 * hitPadding,
                                  headerMaxY - headerMinY + 2 * hitPadding);

    // Draw metrics if any are enabled
    if (m_distanceEnabled || m_timeEnabled || m_speedEnabled || m_paceEnabled || m_heartRateEnabled || m_ascentEnabled || m_descentEnabled) {
        // Create metric fonts (number bigger and bold, label smaller and italic)
        int metricNumberFontSize = static_cast<int>(displayFontSize * 1.2); // 1.2x base size
        int metricLabelFontSize = static_cast<int>(displayFontSize * 0.7);  // 0.7x base size
        wxFont metricNumberFont = wxFont(wxFontInfo(metricNumberFontSize).Bold());
        wxFont metricLabelFont = wxFont(wxFontInfo(metricLabelFontSize).Italic());

        // Initialize metrics bounding box tracking
        int metricsMinX = INT_MAX;
        int metricsMinY = INT_MAX;
        int metricsMaxX = INT_MIN;
        int metricsMaxY = INT_MIN;

        if (m_metadataLayout == 2) {
            // BOTTOM CENTER: Horizontal layout
            // Collect enabled metrics with their dimensions
            struct MetricInfo {
                wxString value;
                wxString label;
                int width;  // Max width of value and label
            };
            std::vector<MetricInfo> metrics;

            // Measure each enabled metric
            if (m_distanceEnabled && !m_distanceValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_distanceValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_distanceLabel);
                metrics.push_back({m_distanceValue, m_distanceLabel, std::max(vw.x, lw.x)});
            }
            if (m_timeEnabled && !m_timeValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_timeValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_timeLabel);
                metrics.push_back({m_timeValue, m_timeLabel, std::max(vw.x, lw.x)});
            }
            if (m_speedEnabled && !m_speedValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_speedValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_speedLabel);
                metrics.push_back({m_speedValue, m_speedLabel, std::max(vw.x, lw.x)});
            }
            if (m_paceEnabled && !m_paceValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_paceValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_paceLabel);
                metrics.push_back({m_paceValue, m_paceLabel, std::max(vw.x, lw.x)});
            }
            if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_heartRateValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_heartRateLabel);
                metrics.push_back({m_heartRateValue, m_heartRateLabel, std::max(vw.x, lw.x)});
            }
            if (m_ascentEnabled && !m_ascentValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_ascentValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_ascentLabel);
                metrics.push_back({m_ascentValue, m_ascentLabel, std::max(vw.x, lw.x)});
            }
            if (m_descentEnabled && !m_descentValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize vw = dc.GetTextExtent(m_descentValue);
                dc.SetFont(metricLabelFont);
                wxSize lw = dc.GetTextExtent(m_descentLabel);
                metrics.push_back({m_descentValue, m_descentLabel, std::max(vw.x, lw.x)});
            }

            if (!metrics.empty()) {
                // Calculate total width with spacing between metric groups
                int metricSpacing = FromDIP(20);
                int totalWidth = 0;
                for (const auto& m : metrics) {
                    totalWidth += m.width;
                }
                totalWidth += (metrics.size() - 1) * metricSpacing;

                // Center the metrics horizontally and apply offset
                int centerX = drawableArea.x + drawableArea.width / 2;
                int metricX = centerX - totalWidth / 2 + m_metricsOffset.x;
                int metricY = currentY + lineSpacing + m_metricsOffset.y;

                // Track initial position
                metricsMinX = metricX;
                metricsMinY = metricY;

                // Draw each metric group (value + label stacked)
                for (const auto& metric : metrics) {
                    // Draw value (centered in its column)
                    dc.SetFont(metricNumberFont);
                    wxSize valueExtent = dc.GetTextExtent(metric.value);
                    int valueX = metricX + (metric.width - valueExtent.x) / 2;
                    dc.DrawText(metric.value, valueX, metricY);

                    // Draw label (centered in its column)
                    dc.SetFont(metricLabelFont);
                    wxSize labelExtent = dc.GetTextExtent(metric.label);
                    int labelX = metricX + (metric.width - labelExtent.x) / 2;
                    dc.DrawText(metric.label, labelX, metricY + valueExtent.y);

                    // Update bounding box
                    metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                    metricsMaxX = std::max(metricsMaxX, std::max(valueX + valueExtent.x, labelX + labelExtent.x));
                    metricsMaxY = std::max(metricsMaxY, metricY + valueExtent.y + labelExtent.y);

                    metricX += metric.width + metricSpacing;
                }
            }
        } else {
            // LEFT/RIGHT: Vertical layout
            int metricY = currentY + lineSpacing;

            // Draw distance metric
            if (m_distanceEnabled && !m_distanceValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize distanceValueExtent = dc.GetTextExtent(m_distanceValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - distanceValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_distanceValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize distanceLabelExtent = dc.GetTextExtent(m_distanceLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - distanceLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + distanceValueExtent.y;
                dc.DrawText(m_distanceLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + distanceValueExtent.x, labelX + distanceLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + distanceLabelExtent.y);

                metricY += distanceValueExtent.y + distanceLabelExtent.y + lineSpacing;
            }

            // Draw time metric
            if (m_timeEnabled && !m_timeValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize timeValueExtent = dc.GetTextExtent(m_timeValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - timeValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_timeValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize timeLabelExtent = dc.GetTextExtent(m_timeLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - timeLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + timeValueExtent.y;
                dc.DrawText(m_timeLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + timeValueExtent.x, labelX + timeLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + timeLabelExtent.y);

                metricY += timeValueExtent.y + timeLabelExtent.y + lineSpacing;
            }

            // Draw speed metric
            if (m_speedEnabled && !m_speedValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize speedValueExtent = dc.GetTextExtent(m_speedValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - speedValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_speedValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize speedLabelExtent = dc.GetTextExtent(m_speedLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - speedLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + speedValueExtent.y;
                dc.DrawText(m_speedLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + speedValueExtent.x, labelX + speedLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + speedLabelExtent.y);

                metricY += speedValueExtent.y + speedLabelExtent.y + lineSpacing;
            }

            // Draw pace metric
            if (m_paceEnabled && !m_paceValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize paceValueExtent = dc.GetTextExtent(m_paceValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - paceValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_paceValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize paceLabelExtent = dc.GetTextExtent(m_paceLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - paceLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + paceValueExtent.y;
                dc.DrawText(m_paceLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + paceValueExtent.x, labelX + paceLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + paceLabelExtent.y);

                metricY += paceValueExtent.y + paceLabelExtent.y + lineSpacing;
            }

            // Draw heart rate metric
            if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize hrValueExtent = dc.GetTextExtent(m_heartRateValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - hrValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_heartRateValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize hrLabelExtent = dc.GetTextExtent(m_heartRateLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - hrLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + hrValueExtent.y;
                dc.DrawText(m_heartRateLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + hrValueExtent.x, labelX + hrLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + hrLabelExtent.y);

                metricY += hrValueExtent.y + hrLabelExtent.y + lineSpacing;
            }

            // Draw ascent metric
            if (m_ascentEnabled && !m_ascentValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize ascentValueExtent = dc.GetTextExtent(m_ascentValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - ascentValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_ascentValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize ascentLabelExtent = dc.GetTextExtent(m_ascentLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - ascentLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + ascentValueExtent.y;
                dc.DrawText(m_ascentLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + ascentValueExtent.x, labelX + ascentLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + ascentLabelExtent.y);

                metricY += ascentValueExtent.y + ascentLabelExtent.y + lineSpacing;
            }

            // Draw descent metric
            if (m_descentEnabled && !m_descentValue.IsEmpty()) {
                dc.SetFont(metricNumberFont);
                wxSize descentValueExtent = dc.GetTextExtent(m_descentValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - descentValueExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int valueY = metricY + m_metricsOffset.y;
                dc.DrawText(m_descentValue, valueX, valueY);

                dc.SetFont(metricLabelFont);
                wxSize descentLabelExtent = dc.GetTextExtent(m_descentLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - descentLabelExtent.x : drawableArea.x + padding) + m_metricsOffset.x;
                int labelY = valueY + descentValueExtent.y;
                dc.DrawText(m_descentLabel, labelX, labelY);

                // Update bounding box
                metricsMinX = std::min(metricsMinX, std::min(valueX, labelX));
                metricsMinY = std::min(metricsMinY, valueY);
                metricsMaxX = std::max(metricsMaxX, std::max(valueX + descentValueExtent.x, labelX + descentLabelExtent.x));
                metricsMaxY = std::max(metricsMaxY, labelY + descentLabelExtent.y);
            }
        }

        // Store metrics bounding box with padding for easier hit detection
        if (metricsMinX != INT_MAX && metricsMinY != INT_MAX) {
            const int hitPadding = FromDIP(5);
            m_metricsBoundingBox = wxRect(metricsMinX - hitPadding,
                                          metricsMinY - hitPadding,
                                          metricsMaxX - metricsMinX + 2 * hitPadding,
                                          metricsMaxY - metricsMinY + 2 * hitPadding);
        } else {
            // No metrics were drawn
            m_metricsBoundingBox = wxRect();
        }
    } else {
        // No metrics enabled
        m_metricsBoundingBox = wxRect();
    }
}

void ShareImagePanel::DrawMetadataOnBitmap(wxBitmap& bitmap, const wxSize& bitmapSize)
{
    if (!m_metadataEnabled || !bitmap.IsOk()) {
        return;
    }

    wxMemoryDC memDC(bitmap);

    // Calculate scale factors from display coordinates to bitmap coordinates
    wxSize displaySize = m_displayBitmap.GetSize();
    double scaleX = (displaySize.x > 0) ? static_cast<double>(bitmapSize.x) / displaySize.x : 1.0;
    double scaleY = (displaySize.y > 0) ? static_cast<double>(bitmapSize.y) / displaySize.y : 1.0;

    // Calculate scaled offsets
    int scaledHeaderOffsetX = static_cast<int>(m_headerOffset.x * scaleX);
    int scaledHeaderOffsetY = static_cast<int>(m_headerOffset.y * scaleY);
    int scaledMetricsOffsetX = static_cast<int>(m_metricsOffset.x * scaleX);
    int scaledMetricsOffsetY = static_cast<int>(m_metricsOffset.y * scaleY);

    // Calculate font size as percentage of bitmap width (original resolution)
    int baseFontSize = static_cast<int>((m_metadataFontSize / 100.0) * bitmapSize.x);
    int displayFontSize = std::max(8, baseFontSize);
    int iconFontSize = static_cast<int>(displayFontSize * 1.5);
    int dateFontSize = static_cast<int>(displayFontSize * 0.75);

    // Create fonts
    wxFont nameFont = wxFont(wxFontInfo(displayFontSize).Bold().Italic());
    wxFont dateFont = wxFont(wxFontInfo(dateFontSize));

    // Load icon font
    wxFont iconFont;
    wxString iconPath = DataDirectoryResolver::FindDataFile("connect-icons.ttf");
    if (!iconPath.IsEmpty() && wxFileExists(iconPath)) {
        if (wxFont::AddPrivateFont(iconPath)) {
            iconFont = wxFont(wxFontInfo(iconFontSize).FaceName("connect-icons"));
        }
    }

    memDC.SetTextForeground(m_metadataColor);

    // Measure text sizes
    memDC.SetFont(iconFont);
    wxSize iconExtent = memDC.GetTextExtent(m_sportIcon);

    memDC.SetFont(nameFont);
    wxSize nameExtent = memDC.GetTextExtent(m_activityName);

    memDC.SetFont(dateFont);
    wxSize dateExtent = memDC.GetTextExtent(m_activityDate);

    // Calculate padding proportional to image size
    int padding = static_cast<int>(bitmapSize.x * 0.02); // 2% of width
    int lineSpacing = static_cast<int>(displayFontSize * 0.3); // 30% of font size

    // Determine drawable area (full bitmap if no crop, otherwise need to calculate)
    wxRect drawableArea(0, 0, bitmapSize.x, bitmapSize.y);

    // Calculate position based on layout
    int x, y;
    int rightEdge = drawableArea.GetRight() - padding; // For right-alignment
    int iconSpacing = static_cast<int>(bitmapSize.x * 0.01); // 1% of width

    if (m_metadataLayout == 0) {
        // Left layout
        x = drawableArea.x + padding;
        y = drawableArea.y + padding;
    } else if (m_metadataLayout == 1) {
        // Right layout (right-aligned)
        int totalWidth = iconExtent.x + iconSpacing + nameExtent.x;
        x = rightEdge - totalWidth;
        y = drawableArea.y + padding;
    } else {
        // Bottom center layout
        // First, count enabled metrics to calculate total height needed
        int enabledMetricsCount = 0;
        if (m_distanceEnabled && !m_distanceValue.IsEmpty()) enabledMetricsCount++;
        if (m_timeEnabled && !m_timeValue.IsEmpty()) enabledMetricsCount++;
        if (m_speedEnabled && !m_speedValue.IsEmpty()) enabledMetricsCount++;
        if (m_paceEnabled && !m_paceValue.IsEmpty()) enabledMetricsCount++;
        if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) enabledMetricsCount++;
        if (m_ascentEnabled && !m_ascentValue.IsEmpty()) enabledMetricsCount++;
        if (m_descentEnabled && !m_descentValue.IsEmpty()) enabledMetricsCount++;

        // Calculate metric row height if metrics are enabled
        int metricRowHeight = 0;
        if (enabledMetricsCount > 0) {
            int metricNumberFontSize = static_cast<int>(displayFontSize * 1.2);
            int metricLabelFontSize = static_cast<int>(displayFontSize * 0.7);
            wxFont metricNumberFont = wxFont(wxFontInfo(metricNumberFontSize).Bold());
            wxFont metricLabelFont = wxFont(wxFontInfo(metricLabelFontSize).Italic());

            memDC.SetFont(metricNumberFont);
            wxSize sampleValue = memDC.GetTextExtent("00:00");
            memDC.SetFont(metricLabelFont);
            wxSize sampleLabel = memDC.GetTextExtent("Label");
            metricRowHeight = sampleValue.y + sampleLabel.y;
        }

        // Calculate total height: title + date + metrics
        int totalHeight = nameExtent.y;
        if (!m_activityDate.IsEmpty()) {
            totalHeight += lineSpacing + dateExtent.y;
        }
        if (enabledMetricsCount > 0) {
            totalHeight += lineSpacing * 2 + metricRowHeight;
        }

        // Position from bottom with calculated height
        y = drawableArea.GetBottom() - padding - totalHeight;

        // Center the icon+name horizontally
        int totalWidth = iconExtent.x + iconSpacing + nameExtent.x;
        x = drawableArea.x + (drawableArea.width - totalWidth) / 2;
    }

    // Apply header offset
    x += scaledHeaderOffsetX;
    y += scaledHeaderOffsetY;

    // Draw sport icon
    if (!m_sportIcon.IsEmpty() && iconFont.IsOk()) {
        memDC.SetFont(iconFont);
        memDC.DrawText(m_sportIcon, x, y);
        x += iconExtent.x + iconSpacing;
    }

    // Draw activity name
    memDC.SetFont(nameFont);
    memDC.DrawText(m_activityName, x, y);

    // Draw date on second line
    int currentY = y + nameExtent.y + lineSpacing;
    if (!m_activityDate.IsEmpty()) {
        memDC.SetFont(dateFont);
        int dateX;
        if (m_metadataLayout == 0) {
            // Left layout: align with left padding
            dateX = drawableArea.x + padding + scaledHeaderOffsetX;
        } else if (m_metadataLayout == 1) {
            // Right layout: right-align the date
            dateX = rightEdge - dateExtent.x + scaledHeaderOffsetX;
        } else {
            // Bottom center: center the date independently
            int centerX = drawableArea.x + drawableArea.width / 2;
            dateX = centerX - dateExtent.x / 2 + scaledHeaderOffsetX;
        }
        memDC.DrawText(m_activityDate, dateX, currentY);
        currentY += dateExtent.y + lineSpacing;
    }

    // Draw metrics if any are enabled
    if (m_distanceEnabled || m_timeEnabled || m_speedEnabled || m_paceEnabled || m_heartRateEnabled || m_ascentEnabled || m_descentEnabled) {
        // Create metric fonts
        int metricNumberFontSize = static_cast<int>(displayFontSize * 1.2);
        int metricLabelFontSize = static_cast<int>(displayFontSize * 0.7);
        wxFont metricNumberFont = wxFont(wxFontInfo(metricNumberFontSize).Bold());
        wxFont metricLabelFont = wxFont(wxFontInfo(metricLabelFontSize).Italic());

        if (m_metadataLayout == 2) {
            // BOTTOM CENTER: Horizontal layout
            // Collect enabled metrics with their dimensions
            struct MetricInfo {
                wxString value;
                wxString label;
                int width;  // Max width of value and label
            };
            std::vector<MetricInfo> metrics;

            // Measure each enabled metric
            if (m_distanceEnabled && !m_distanceValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_distanceValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_distanceLabel);
                metrics.push_back({m_distanceValue, m_distanceLabel, std::max(vw.x, lw.x)});
            }
            if (m_timeEnabled && !m_timeValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_timeValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_timeLabel);
                metrics.push_back({m_timeValue, m_timeLabel, std::max(vw.x, lw.x)});
            }
            if (m_speedEnabled && !m_speedValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_speedValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_speedLabel);
                metrics.push_back({m_speedValue, m_speedLabel, std::max(vw.x, lw.x)});
            }
            if (m_paceEnabled && !m_paceValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_paceValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_paceLabel);
                metrics.push_back({m_paceValue, m_paceLabel, std::max(vw.x, lw.x)});
            }
            if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_heartRateValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_heartRateLabel);
                metrics.push_back({m_heartRateValue, m_heartRateLabel, std::max(vw.x, lw.x)});
            }
            if (m_ascentEnabled && !m_ascentValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_ascentValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_ascentLabel);
                metrics.push_back({m_ascentValue, m_ascentLabel, std::max(vw.x, lw.x)});
            }
            if (m_descentEnabled && !m_descentValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize vw = memDC.GetTextExtent(m_descentValue);
                memDC.SetFont(metricLabelFont);
                wxSize lw = memDC.GetTextExtent(m_descentLabel);
                metrics.push_back({m_descentValue, m_descentLabel, std::max(vw.x, lw.x)});
            }

            if (!metrics.empty()) {
                // Calculate total width with spacing between metric groups
                int metricSpacing = static_cast<int>(bitmapSize.x * 0.02); // 2% of width
                int totalWidth = 0;
                for (const auto& m : metrics) {
                    totalWidth += m.width;
                }
                totalWidth += (metrics.size() - 1) * metricSpacing;

                // Center the metrics horizontally and apply scaled offset
                int centerX = drawableArea.x + drawableArea.width / 2;
                int metricX = centerX - totalWidth / 2 + scaledMetricsOffsetX;
                int metricY = currentY + lineSpacing + scaledMetricsOffsetY;

                // Draw each metric group (value + label stacked)
                for (const auto& metric : metrics) {
                    // Draw value (centered in its column)
                    memDC.SetFont(metricNumberFont);
                    wxSize valueExtent = memDC.GetTextExtent(metric.value);
                    int valueX = metricX + (metric.width - valueExtent.x) / 2;
                    memDC.DrawText(metric.value, valueX, metricY);

                    // Draw label (centered in its column)
                    memDC.SetFont(metricLabelFont);
                    wxSize labelExtent = memDC.GetTextExtent(metric.label);
                    int labelX = metricX + (metric.width - labelExtent.x) / 2;
                    memDC.DrawText(metric.label, labelX, metricY + valueExtent.y);

                    metricX += metric.width + metricSpacing;
                }
            }
        } else {
            // LEFT/RIGHT: Vertical layout
            int metricY = currentY + lineSpacing;

            // Draw distance metric
            if (m_distanceEnabled && !m_distanceValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize distanceValueExtent = memDC.GetTextExtent(m_distanceValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - distanceValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_distanceValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize distanceLabelExtent = memDC.GetTextExtent(m_distanceLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - distanceLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + distanceValueExtent.y;
                memDC.DrawText(m_distanceLabel, labelX, labelY);

                metricY += distanceValueExtent.y + distanceLabelExtent.y + lineSpacing;
            }

            // Draw time metric
            if (m_timeEnabled && !m_timeValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize timeValueExtent = memDC.GetTextExtent(m_timeValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - timeValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_timeValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize timeLabelExtent = memDC.GetTextExtent(m_timeLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - timeLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + timeValueExtent.y;
                memDC.DrawText(m_timeLabel, labelX, labelY);

                metricY += timeValueExtent.y + timeLabelExtent.y + lineSpacing;
            }

            // Draw speed metric
            if (m_speedEnabled && !m_speedValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize speedValueExtent = memDC.GetTextExtent(m_speedValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - speedValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_speedValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize speedLabelExtent = memDC.GetTextExtent(m_speedLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - speedLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + speedValueExtent.y;
                memDC.DrawText(m_speedLabel, labelX, labelY);

                metricY += speedValueExtent.y + speedLabelExtent.y + lineSpacing;
            }

            // Draw pace metric
            if (m_paceEnabled && !m_paceValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize paceValueExtent = memDC.GetTextExtent(m_paceValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - paceValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_paceValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize paceLabelExtent = memDC.GetTextExtent(m_paceLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - paceLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + paceValueExtent.y;
                memDC.DrawText(m_paceLabel, labelX, labelY);

                metricY += paceValueExtent.y + paceLabelExtent.y + lineSpacing;
            }

            // Draw heart rate metric
            if (m_heartRateEnabled && !m_heartRateValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize hrValueExtent = memDC.GetTextExtent(m_heartRateValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - hrValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_heartRateValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize hrLabelExtent = memDC.GetTextExtent(m_heartRateLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - hrLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + hrValueExtent.y;
                memDC.DrawText(m_heartRateLabel, labelX, labelY);

                metricY += hrValueExtent.y + hrLabelExtent.y + lineSpacing;
            }

            // Draw ascent metric
            if (m_ascentEnabled && !m_ascentValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize ascentValueExtent = memDC.GetTextExtent(m_ascentValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - ascentValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_ascentValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize ascentLabelExtent = memDC.GetTextExtent(m_ascentLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - ascentLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + ascentValueExtent.y;
                memDC.DrawText(m_ascentLabel, labelX, labelY);

                metricY += ascentValueExtent.y + ascentLabelExtent.y + lineSpacing;
            }

            // Draw descent metric
            if (m_descentEnabled && !m_descentValue.IsEmpty()) {
                memDC.SetFont(metricNumberFont);
                wxSize descentValueExtent = memDC.GetTextExtent(m_descentValue);
                int valueX = ((m_metadataLayout == 1) ? rightEdge - descentValueExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int valueY = metricY + scaledMetricsOffsetY;
                memDC.DrawText(m_descentValue, valueX, valueY);

                memDC.SetFont(metricLabelFont);
                wxSize descentLabelExtent = memDC.GetTextExtent(m_descentLabel);
                int labelX = ((m_metadataLayout == 1) ? rightEdge - descentLabelExtent.x : drawableArea.x + padding) + scaledMetricsOffsetX;
                int labelY = valueY + descentValueExtent.y;
                memDC.DrawText(m_descentLabel, labelX, labelY);
            }
        }
    }

    memDC.SelectObject(wxNullBitmap);
}

ShareImagePanel::MetadataDragUnit ShareImagePanel::GetMetadataUnitAtPosition(const wxPoint& pos) const
{
    if (!m_metadataEnabled || !m_hasImage) {
        return META_DRAG_NONE;
    }

    // Check header first (smaller target, higher priority)
    if (m_headerBoundingBox.Contains(pos)) {
        return META_DRAG_HEADER;
    }

    // Check metrics
    if (m_metricsBoundingBox.Contains(pos)) {
        return META_DRAG_METRICS;
    }

    return META_DRAG_NONE;
}
