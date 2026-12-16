#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <wx/panel.h>
#include <wx/bitmap.h>
#include <vector>
#include <string>
#include <memory>
#include "../interfaces/IActivityPanel.hpp"
#include "GPSTypes.hpp"

#include <osmscout/db/Database.h>
#include <osmscout/projection/MercatorProjection.h>
#include <osmscoutmap/MapService.h>
#include <osmscoutmap/StyleConfig.h>
#include <osmscoutmap/MapParameter.h>
#include <osmscoutmap/MapData.h>

class MapPanel : public wxPanel, public IActivityPanel {
public:
    MapPanel(wxWindow* parent);
    virtual ~MapPanel();

    // IActivityPanel interface
    void OnTabActivated(const std::string& activityFilePath) override;
    void OnTabDeactivated() override;

    // Main interface (matching MapPanel)
    void SetTrack(const std::vector<GPSPoint>& track, const std::string& activityName = "");
    void LoadTrack(const std::string& fitFilePath);
    void SetOSMFile(const std::string& pbf_path);
    void ClearMap();

    // Navigation
    void ZoomToTrack();
    void ZoomIn();
    void ZoomOut();
    void ResetView();

    // Status
    bool HasTrack() const { return !m_currentTrack.empty(); }
    bool HasOSMData() const { return m_osmscoutLoaded; }
    bool IsOSMScoutAvailable() const;

private:
    // Event handlers
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void OnMouseWheel(wxMouseEvent& event);
    void OnMouseLeftDown(wxMouseEvent& event);
    void OnMouseLeftUp(wxMouseEvent& event);
    void OnMouseMotion(wxMouseEvent& event);
    void OnRightClick(wxMouseEvent& event);

    // Rendering
    void RenderMap();
    void DrawTrackOnly();
    void DrawTrackOverlay(wxMemoryDC& dc, const wxRect& rect);

    // OSM data handling
    bool CheckAndConvertPBFToOsmScout(const std::string& pbf_path);
    std::string GetOsmScoutDatabasePath(const std::string& pbf_path);
    bool InitializeOsmScout(const std::string& db_path);
    void LoadMapData();

    // Coordinate conversion
    wxPoint LatLonToScreen(double lat, double lon) const;
    void ScreenToLatLon(int x, int y, double& lat, double& lon) const;

    // UI helpers
    void ShowContextMenu(const wxPoint& pos);
    void UpdateStatusText();

    // Member variables
    std::vector<GPSPoint> m_currentTrack;
    std::string m_activityName;
    std::string m_pbfPath;
    std::string m_osmscoutDbPath;

    // OSMScout objects
    osmscout::DatabaseRef m_database;
    osmscout::MapServiceRef m_mapService;
    osmscout::StyleConfigRef m_styleConfig;
    osmscout::MercatorProjection m_projection;
    osmscout::MapParameter m_drawParameter;
    osmscout::MapData m_mapData;

    // Rendering state
    wxBitmap m_cachedBitmap;
    bool m_osmscoutLoaded;
    bool m_needsRedraw;

    // View state
    BoundingBox m_trackBounds;
    double m_centerLat;
    double m_centerLon;
    double m_magnification;  // OSMScout magnification level

    // Mouse interaction
    bool m_isDragging;
    wxPoint m_dragStart;
    double m_dragStartLat;
    double m_dragStartLon;

    wxDECLARE_EVENT_TABLE();
};
