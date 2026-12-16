#include "MapPanel.hpp"
#include "../utils/SettingsManager.hpp"
#include "../utils/DataDirectoryResolver.hpp"
#include "parsers/binary-mapper.hpp"
#include "parsers/coordinates-scanner.hpp"

#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/settings.h>
#include <wx/menu.h>
#include <wx/progdlg.h>
#include <wx/process.h>
#include <wx/txtstrm.h>
#include <filesystem>
#include <cmath>

#include <osmscoutmapcairo/MapPainterCairo.h>
#include <cairo.h>

namespace fs = std::filesystem;

// Event table
wxBEGIN_EVENT_TABLE(MapPanel, wxPanel)
    EVT_PAINT(MapPanel::OnPaint)
    EVT_SIZE(MapPanel::OnSize)
    EVT_MOUSEWHEEL(MapPanel::OnMouseWheel)
    EVT_LEFT_DOWN(MapPanel::OnMouseLeftDown)
    EVT_LEFT_UP(MapPanel::OnMouseLeftUp)
    EVT_MOTION(MapPanel::OnMouseMotion)
    EVT_RIGHT_DOWN(MapPanel::OnRightClick)
wxEND_EVENT_TABLE()

MapPanel::MapPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY)
    , m_osmscoutLoaded(false)
    , m_needsRedraw(true)
    , m_centerLat(0.0)
    , m_centerLon(0.0)
    , m_magnification(64000.0)  // Default zoom level
    , m_isDragging(false)
    , m_dragStartLat(0.0)
    , m_dragStartLon(0.0)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);

    // Load settings and initialize OSM data if available
    SettingsManager& settings = SettingsManager::Instance();
    wxString pbfPath = settings.GetString("map_osm_file", "");
    if (!pbfPath.IsEmpty()) {
        printf("OSMScout: Found PBF path in settings: %s\n", pbfPath.c_str());
        fflush(stdout);
        SetOSMFile(pbfPath.ToStdString());
    }

    printf("OSMScout map panel initialized (libosmscout available)\n");
    fflush(stdout);
}

MapPanel::~MapPanel() {
    if (m_database) {
        m_database->Close();
    }
}

bool MapPanel::IsOSMScoutAvailable() const {
    return true;
}

// IActivityPanel interface
void MapPanel::OnTabActivated(const std::string& activityFilePath) {
    if (!activityFilePath.empty()) {
        LoadTrack(activityFilePath);
    }
    m_needsRedraw = true;
    Refresh();
}

void MapPanel::OnTabDeactivated() {
    // Nothing to do on deactivation
}

// Main interface
void MapPanel::SetTrack(const std::vector<GPSPoint>& track, const std::string& activityName) {
    m_currentTrack = track;
    m_activityName = activityName;

    // Calculate bounding box
    m_trackBounds = BoundingBox();
    for (const auto& point : m_currentTrack) {
        m_trackBounds.extend(point.latitude, point.longitude);
    }

    m_needsRedraw = true;
    Refresh();
}

void MapPanel::LoadTrack(const std::string& fitFilePath) {
    if (!fs::exists(fitFilePath)) {
        wxLogError("FIT file not found: %s", fitFilePath);
        return;
    }

    try {
        std::vector<int32_t> latitudes, longitudes;

        darauble::BinaryMapper mapper{fs::path(fitFilePath)};
        darauble::CoordinatesScanner scanner{mapper, FIT_SPORT_ALL, latitudes, longitudes};
        scanner.scan();

        // Convert to GPSPoint vector
        std::vector<GPSPoint> track;
        track.reserve(latitudes.size());

        for (size_t i = 0; i < latitudes.size() && i < longitudes.size(); ++i) {
            if (latitudes[i] != FIT_SINT32_INVALID && longitudes[i] != FIT_SINT32_INVALID) {
                GPSPoint point;
                point.latitude = latitudes[i] / 11930464.7111; // Convert from semicircles to degrees
                point.longitude = longitudes[i] / 11930464.7111;
                point.altitude = 0.0;
                point.timestamp = 0;
                track.push_back(point);
            }
        }

        fs::path path(fitFilePath);
        SetTrack(track, path.filename().string());

        if (HasTrack()) {
            ZoomToTrack();
        }
    }
    catch (const std::exception& e) {
        wxLogError("Error loading track: %s", e.what());
    }
}

void MapPanel::SetOSMFile(const std::string& pbf_path) {
    m_pbfPath = pbf_path;

    if (pbf_path.empty()) {
        m_osmscoutLoaded = false;
        m_needsRedraw = true;
        Refresh();
        return;
    }

    if (!CheckAndConvertPBFToOsmScout(pbf_path)) {
        wxLogError("Failed to prepare OSMScout database");
        return;
    }

    if (!InitializeOsmScout(m_osmscoutDbPath)) {
        wxLogError("Failed to initialize OSMScout");
        return;
    }

    m_osmscoutLoaded = true;

    m_needsRedraw = true;
    Refresh();
}

void MapPanel::ClearMap() {
    m_currentTrack.clear();
    m_activityName.clear();
    m_trackBounds = BoundingBox();
    m_cachedBitmap = wxBitmap();
    m_needsRedraw = true;
    Refresh();
}

// Navigation
void MapPanel::ZoomToTrack() {
    if (!HasTrack() || !m_trackBounds.isValid()) {
        return;
    }

    BoundingBox bounds = m_trackBounds;
    bounds.addPadding(0.15);  // 15% padding like MapPanel

    m_centerLat = (bounds.min_lat + bounds.max_lat) / 2.0;
    m_centerLon = (bounds.min_lon + bounds.max_lon) / 2.0;

    // Calculate appropriate magnification for the bounding box
    wxSize clientSize = GetClientSize();
    if (clientSize.x > 0 && clientSize.y > 0) {
        double latRange = bounds.max_lat - bounds.min_lat;
        double lonRange = bounds.max_lon - bounds.min_lon;

        // Avoid division by zero
        if (latRange <= 0) latRange = 0.001;
        if (lonRange <= 0) lonRange = 0.001;

        // Calculate meters per pixel needed to fit the bounds
        // At equator: 1 degree latitude ≈ 111,320 meters
        // Adjust longitude by cosine of latitude for Mercator projection
        double centerLatRad = m_centerLat * M_PI / 180.0;
        double latMeters = latRange * 111320.0;
        double lonMeters = lonRange * 111320.0 * std::cos(centerLatRad);

        // Calculate required meters per pixel for each dimension
        double metersPerPixelLat = latMeters / clientSize.y;
        double metersPerPixelLon = lonMeters / clientSize.x;

        // Use the larger value (zoom out more) to ensure everything fits
        double metersPerPixel = std::max(metersPerPixelLat, metersPerPixelLon);

        // OSMScout magnification formula:
        // magnification = 2^level
        // At magnification M and DPI D, the ground resolution is:
        // metersPerPixel ≈ (40075017 / (256 * M)) where 40075017 is Earth's circumference in meters
        // Solving for M: M = 40075017 / (256 * metersPerPixel)

        const double EARTH_CIRCUMFERENCE = 40075017.0;  // meters at equator
        const double TILE_SIZE = 256.0;  // standard tile size

        double calculatedMag = EARTH_CIRCUMFERENCE / (TILE_SIZE * metersPerPixel);

        // Clamp to reasonable values (level 0 to level 20)
        // Level 0 (world): mag = 1
        // Level 20 (house): mag = 1048576
        m_magnification = std::max(1.0, std::min(1048576.0, calculatedMag));

        printf("ZoomToTrack: bounds=(%.4f,%.4f)-(%.4f,%.4f), metersPerPixel=%.2f, magnification=%.1f (level ~%.1f)\n",
               bounds.min_lat, bounds.min_lon, bounds.max_lat, bounds.max_lon,
               metersPerPixel, m_magnification, log2(m_magnification));
        fflush(stdout);
    }

    m_needsRedraw = true;
    Refresh();
}

void MapPanel::ZoomIn() {
    m_magnification *= 1.5;
    m_needsRedraw = true;
    Refresh();
}

void MapPanel::ZoomOut() {
    m_magnification /= 1.5;
    m_needsRedraw = true;
    Refresh();
}

void MapPanel::ResetView() {
    if (HasTrack()) {
        ZoomToTrack();
    } else {
        m_centerLat = 0.0;
        m_centerLon = 0.0;
        m_magnification = 64000.0;
        m_needsRedraw = true;
        Refresh();
    }
}

// Event handlers
void MapPanel::OnPaint(wxPaintEvent& event) {
    wxAutoBufferedPaintDC dc(this);
    wxSize clientSize = GetClientSize();

    if (m_needsRedraw) {
        RenderMap();
        m_needsRedraw = false;
    }

    if (m_cachedBitmap.IsOk()) {
        dc.DrawBitmap(m_cachedBitmap, 0, 0, false);
    } else {
        dc.SetBackground(*wxWHITE_BRUSH);
        dc.Clear();

        wxString message;
        wxColour color;

        if (!m_osmscoutLoaded) {
            message = "No OSM data loaded\nGo to Settings and select an OSM PBF file";
            color = wxColour(100, 100, 100);
        } else if (m_currentTrack.empty()) {
            message = "No activity loaded\nSelect a FIT file with GPS coordinates";
            color = *wxLIGHT_GREY;
        } else {
            message = "Map rendering failed";
            color = *wxRED;
        }

        dc.SetTextForeground(color);
        dc.DrawLabel(message, wxRect(0, 0, clientSize.x, clientSize.y), wxALIGN_CENTER);
    }
}

void MapPanel::OnSize(wxSizeEvent& event) {
    m_needsRedraw = true;
    Refresh();
    event.Skip();
}

void MapPanel::OnMouseWheel(wxMouseEvent& event) {
    int rotation = event.GetWheelRotation();
    if (rotation > 0) {
        ZoomIn();
    } else if (rotation < 0) {
        ZoomOut();
    }
}

void MapPanel::OnMouseLeftDown(wxMouseEvent& event) {
    m_isDragging = true;
    m_dragStart = event.GetPosition();
    m_dragStartLat = m_centerLat;
    m_dragStartLon = m_centerLon;
    CaptureMouse();
}

void MapPanel::OnMouseLeftUp(wxMouseEvent& event) {
    if (m_isDragging) {
        m_isDragging = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
    }
}

void MapPanel::OnMouseMotion(wxMouseEvent& event) {
    if (m_isDragging && event.LeftIsDown()) {
        wxPoint currentPos = event.GetPosition();
        wxPoint delta = currentPos - m_dragStart;

        // Calculate degrees per pixel based on OSMScout magnification
        // At magnification M, the map scale is roughly:
        // metersPerPixel = EARTH_CIRCUMFERENCE / (256 * M)
        // degreesPerPixel = metersPerPixel / 111320

        const double EARTH_CIRCUMFERENCE = 40075017.0;
        const double TILE_SIZE = 256.0;
        const double METERS_PER_DEGREE = 111320.0;

        double metersPerPixel = EARTH_CIRCUMFERENCE / (TILE_SIZE * m_magnification);
        double degreesPerPixel = metersPerPixel / METERS_PER_DEGREE;

        // Apply delta (negative for x because drag right = pan left)
        // Adjust longitude by cosine of latitude for Mercator projection
        double centerLatRad = m_dragStartLat * M_PI / 180.0;
        double lonDegreesPerPixel = degreesPerPixel / std::cos(centerLatRad);

        m_centerLon = m_dragStartLon - delta.x * lonDegreesPerPixel;
        m_centerLat = m_dragStartLat + delta.y * degreesPerPixel;  // Positive because screen Y is inverted

        m_needsRedraw = true;
        Refresh();
    }
}

void MapPanel::OnRightClick(wxMouseEvent& event) {
    ShowContextMenu(event.GetPosition());
}

// Rendering
void MapPanel::RenderMap() {
    wxSize clientSize = GetClientSize();
    if (clientSize.x <= 0 || clientSize.y <= 0) {
        return;
    }

    if (m_osmscoutLoaded && m_database && m_styleConfig) {
        printf("OSMScout: Starting map render (size: %dx%d)\n", clientSize.x, clientSize.y);
        fflush(stdout);
        // Load map data for current view
        LoadMapData();

        // Create Cairo surface
        cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                               clientSize.x,
                                                               clientSize.y);
        cairo_t* cr = cairo_create(surface);

        // Create MapPainter and render
        osmscout::MapPainterCairo painter(m_styleConfig);

        if (painter.DrawMap(m_projection, m_drawParameter, m_mapData, cr)) {
            // Convert Cairo surface to wxBitmap
            cairo_surface_flush(surface);
            unsigned char* data = cairo_image_surface_get_data(surface);
            int stride = cairo_image_surface_get_stride(surface);

            // Create wxImage from Cairo data
            wxImage image(clientSize.x, clientSize.y);
            unsigned char* rgb = image.GetData();
            unsigned char* alpha = image.GetAlpha();
            if (!alpha) {
                image.InitAlpha();
                alpha = image.GetAlpha();
            }

            // Convert ARGB32 (Cairo) to RGB + Alpha (wxImage)
            for (int y = 0; y < clientSize.y; ++y) {
                unsigned char* row = data + y * stride;
                for (int x = 0; x < clientSize.x; ++x) {
                    // Cairo stores as BGRA on little-endian systems
                    unsigned char b = row[x * 4 + 0];
                    unsigned char g = row[x * 4 + 1];
                    unsigned char r = row[x * 4 + 2];
                    unsigned char a = row[x * 4 + 3];

                    int idx = (y * clientSize.x + x);
                    rgb[idx * 3 + 0] = r;
                    rgb[idx * 3 + 1] = g;
                    rgb[idx * 3 + 2] = b;
                    alpha[idx] = a;
                }
            }

            m_cachedBitmap = wxBitmap(image);

            // Draw track overlay if we have a track
            if (!m_currentTrack.empty()) {
                wxMemoryDC dc(m_cachedBitmap);
                DrawTrackOverlay(dc, wxRect(0, 0, clientSize.x, clientSize.y));
                dc.SelectObject(wxNullBitmap);
            }
        } else {
            wxLogError("Failed to render map with MapPainterCairo");
            DrawTrackOnly();  // Fallback
        }

        // Cleanup Cairo
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
    } else {
        printf("OSMScout: Falling back to track-only rendering (loaded=%d, has_db=%d, has_style=%d)\n",
               m_osmscoutLoaded,
               m_database ? 1 : 0,
               m_styleConfig ? 1 : 0
        );
        fflush(stdout);
        DrawTrackOnly();
    }
}

void MapPanel::DrawTrackOnly() {
    wxSize clientSize = GetClientSize();
    m_cachedBitmap = wxBitmap(clientSize.x, clientSize.y);

    wxMemoryDC dc(m_cachedBitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();

    if (!m_currentTrack.empty()) {
        DrawTrackOverlay(dc, wxRect(0, 0, clientSize.x, clientSize.y));
    }

    dc.SelectObject(wxNullBitmap);
}

void MapPanel::DrawTrackOverlay(wxMemoryDC& dc, const wxRect& rect) {
    if (m_currentTrack.empty() || !m_trackBounds.isValid()) {
        return;
    }

    // Simple track rendering
    wxGraphicsContext* gc = wxGraphicsContext::Create(dc);
    if (!gc) return;

    gc->SetPen(wxPen(wxColour(255, 0, 0), 2));

    wxPoint2DDouble prevPoint;
    bool first = true;

    for (const auto& point : m_currentTrack) {
        wxPoint screenPt = LatLonToScreen(point.latitude, point.longitude);

        if (first) {
            prevPoint = wxPoint2DDouble(screenPt.x, screenPt.y);
            first = false;
        } else {
            gc->StrokeLine(prevPoint.m_x, prevPoint.m_y, screenPt.x, screenPt.y);
            prevPoint = wxPoint2DDouble(screenPt.x, screenPt.y);
        }
    }

    delete gc;
}

// OSM data handling
bool MapPanel::CheckAndConvertPBFToOsmScout(const std::string& pbf_path) {
    if (!fs::exists(pbf_path)) {
        wxLogError("PBF file not found: %s", pbf_path);
        return false;
    }

    std::string db_path = GetOsmScoutDatabasePath(pbf_path);

    // Check if database already exists
    fs::path db_dir(db_path);
    if (fs::exists(db_dir / "types.dat") && fs::exists(db_dir / "router.dat")) {
        m_osmscoutDbPath = db_path;
        return true;
    }

    // Ask user if they want to convert
    wxMessageDialog dlg(this,
        wxString::Format("OSMScout database not found.\n\n"
                        "Would you like to convert the PBF file to OSMScout format?\n"
                        "This may take several minutes depending on file size.\n\n"
                        "PBF: %s\n"
                        "Database: %s",
                        pbf_path, db_path),
        "Convert to OSMScout",
        wxYES_NO | wxICON_QUESTION);

    if (dlg.ShowModal() != wxID_YES) {
        return false;
    }

    // Create output directory
    fs::create_directories(db_dir);

    // Find Import tool and typefile
    std::string import_tool = "/usr/local/bin/Import";
    std::string typefile = "/usr/local/share/osmscout/stylesheets/map.ost";

    if (!fs::exists(import_tool)) {
        wxMessageBox("Import tool not found at: " + import_tool + "\n\n"
                     "Please install libosmscout Import tool.",
                     "Import Tool Missing", wxOK | wxICON_ERROR);
        return false;
    }

    if (!fs::exists(typefile)) {
        wxMessageBox("OSMScout typefile not found at: " + typefile + "\n\n"
                     "Please install libosmscout stylesheets.",
                     "Typefile Missing", wxOK | wxICON_ERROR);
        return false;
    }

    // Build command - use simple space-separated format
    // wxExecute on Unix will use /bin/sh so we don't need explicit quotes for simple paths
    wxString command = wxString::Format("%s --typefile %s --destinationDirectory %s %s",
                                       import_tool, typefile, db_path, pbf_path);

    wxLogMessage("Starting OSMScout import: %s", command);

    // Execute import command with progress dialog
    wxLogMessage("Starting Import with progress tracking");

    wxProgressDialog* progress = new wxProgressDialog(
        "Converting to OSMScout",
        "Preparing to import...",
        27,  // Import has 27 steps
        this,
        wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME | wxPD_ESTIMATED_TIME | wxPD_REMAINING_TIME);

    // Create a process to capture output
    wxProcess* process = new wxProcess(wxPROCESS_REDIRECT);
    long pid = wxExecute(command, wxEXEC_ASYNC, process);

    if (pid == 0) {
        delete progress;
        delete process;
        wxMessageBox("Failed to start Import tool", "Import Error", wxOK | wxICON_ERROR);
        return false;
    }

    // Read output and update progress
    int currentStep = 0;
    wxString lastMessage = "Starting import...";
    wxInputStream* inputStream = process->GetInputStream();
    wxInputStream* errorStream = process->GetErrorStream();
    wxString fullOutput;
    bool userCanceled = false;

    while (wxProcess::Exists(pid)) {
        if (inputStream && inputStream->CanRead()) {
            char buffer[4096];
            inputStream->Read(buffer, sizeof(buffer) - 1);
            size_t bytesRead = inputStream->LastRead();
            buffer[bytesRead] = '\0';

            wxString output(buffer);
            fullOutput += output;

            // Parse for step progress: "+ Step #N - Description..."
            wxArrayString lines = wxSplit(output, '\n');
            for (const wxString& line : lines) {
                if (line.StartsWith("+ Step #")) {
                    // Extract step number and description
                    wxString stepInfo = line.Mid(8);  // Skip "+ Step #"
                    long stepNum;
                    if (stepInfo.BeforeFirst(' ').ToLong(&stepNum)) {
                        currentStep = stepNum;
                        wxString description = stepInfo.AfterFirst('-').Trim();
                        lastMessage = wxString::Format("Step %d/27: %s", stepNum, description);
                        wxLogMessage("%s", lastMessage);
                    }
                }
            }
        }

        if (errorStream && errorStream->CanRead()) {
            char buffer[4096];
            errorStream->Read(buffer, sizeof(buffer) - 1);
            size_t bytesRead = errorStream->LastRead();
            buffer[bytesRead] = '\0';
            fullOutput += wxString(buffer);
        }

        // Update progress dialog
        if (!progress->Update(currentStep, lastMessage)) {
            // User clicked cancel
            userCanceled = true;
            wxKill(pid, wxSIGKILL);
            break;
        }

        wxMilliSleep(100);  // Check every 100ms
        wxYield();  // Process events
    }

    // Wait for process to complete
    long exitCode = -1;
    if (!userCanceled) {
        // Flush remaining output
        while (wxProcess::Exists(pid)) {
            if (inputStream && inputStream->CanRead()) {
                char buffer[4096];
                inputStream->Read(buffer, sizeof(buffer) - 1);
                size_t bytesRead = inputStream->LastRead();
                buffer[bytesRead] = '\0';
                fullOutput += wxString(buffer);
            }
            if (errorStream && errorStream->CanRead()) {
                char buffer[4096];
                errorStream->Read(buffer, sizeof(buffer) - 1);
                size_t bytesRead = errorStream->LastRead();
                buffer[bytesRead] = '\0';
                fullOutput += wxString(buffer);
            }
            wxMilliSleep(100);
            wxYield();
        }

        // Final flush
        if (inputStream) {
            while (inputStream->CanRead()) {
                char buffer[4096];
                inputStream->Read(buffer, sizeof(buffer) - 1);
                size_t bytesRead = inputStream->LastRead();
                buffer[bytesRead] = '\0';
                fullOutput += wxString(buffer);
            }
        }
        if (errorStream) {
            while (errorStream->CanRead()) {
                char buffer[4096];
                errorStream->Read(buffer, sizeof(buffer) - 1);
                size_t bytesRead = errorStream->LastRead();
                buffer[bytesRead] = '\0';
                fullOutput += wxString(buffer);
            }
        }

        // Check for success/failure in output
        if (fullOutput.Contains("!! Import failed")) {
            exitCode = 1;
        } else if (fullOutput.Contains("All done!") || fullOutput.Contains("Step #27")) {
            exitCode = 0;
        }
    }

    delete process;
    delete progress;

    // Check if user canceled
    if (userCanceled) {
        wxLogMessage("Import was canceled by user");
        return false;
    }

    if (exitCode != 0) {
        wxString errorMsg = wxString::Format(
            "Import failed with exit code %ld\n\n"
            "Command:\n%s\n\n"
            "Check the terminal/console output for detailed error messages.",
            exitCode, command);
        wxMessageBox(errorMsg, "Import Failed", wxOK | wxICON_ERROR);
        wxLogError("Import command failed with exit code %ld: %s", exitCode, command);
        return false;
    }

    // Verify output
    if (!fs::exists(db_dir / "types.dat")) {
        wxMessageBox("Import completed but types.dat not found.\n"
                     "The database may be incomplete.",
                     "Import Warning", wxOK | wxICON_WARNING);
        return false;
    }

    m_osmscoutDbPath = db_path;
    wxLogMessage("OSMScout import completed successfully: %s", db_path);

    return true;
}

std::string MapPanel::GetOsmScoutDatabasePath(const std::string& pbf_path) {
    fs::path pbf(pbf_path);
    fs::path db_dir = pbf.parent_path() / (pbf.stem().string() + ".osmscout");
    return db_dir.string();
}

bool MapPanel::InitializeOsmScout(const std::string& db_path) {
    try {
        // Open database
        osmscout::DatabaseParameter databaseParameter;
        m_database = std::make_shared<osmscout::Database>(databaseParameter);

        if (!m_database->Open(db_path)) {
            wxLogError("Cannot open OSMScout database: %s", db_path);
            return false;
        }

        // Create map service
        m_mapService = std::make_shared<osmscout::MapService>(m_database);

        // Load stylesheet - try custom with routes enabled first, then system default
        std::string stylesheetPath;

        // First try custom stylesheet with routes enabled
        wxString customPath = DataDirectoryResolver::FindDataFile("map-style/osmscout-standard-routes.oss");
        if (!customPath.IsEmpty() && fs::exists(customPath.ToStdString())) {
            stylesheetPath = customPath.ToStdString();
            printf("Using custom OSMScout stylesheet with routes: %s\n", stylesheetPath.c_str());
        } else {
            // Fall back to system default
            stylesheetPath = "/usr/local/share/osmscout/stylesheets/standard.oss";
            printf("Using system OSMScout stylesheet: %s\n", stylesheetPath.c_str());
        }
        fflush(stdout);

        if (!fs::exists(stylesheetPath)) {
            wxLogError("Cannot find OSMScout stylesheet at: %s", stylesheetPath);
            return false;
        }

        osmscout::TypeConfigRef typeConfig = m_database->GetTypeConfig();
        m_styleConfig = std::make_shared<osmscout::StyleConfig>(typeConfig);

        if (!m_styleConfig->Load(stylesheetPath)) {
            wxLogError("Cannot load OSMScout stylesheet: %s", stylesheetPath);
            return false;
        }

        // Set icon and pattern paths for map rendering
        wxString dataDir = DataDirectoryResolver::GetDataDirectory();
        wxString iconsDir = dataDir + "/map-style/icons/";  // Trailing slash is important!
        std::list<std::string> iconPaths = { iconsDir.ToStdString() };
        m_drawParameter.SetIconPaths(iconPaths);
        m_drawParameter.SetPatternPaths(iconPaths);
        m_drawParameter.SetIconMode(osmscout::MapParameter::IconMode::OriginalPixmap);
        printf("OSMScout: Set icon paths to: %s (PNG mode)\n", iconsDir.c_str().AsChar());
        fflush(stdout);

        return true;
    }
    catch (const std::exception& e) {
        wxLogError("Exception initializing OSMScout: %s", e.what());
        return false;
    }
}

void MapPanel::LoadMapData() {
    if (!m_mapService) {
        printf("LoadMapData: MapService not available\n");
        fflush(stdout);
        return;
    }

    wxSize clientSize = GetClientSize();
    if (clientSize.x <= 0 || clientSize.y <= 0) {
        printf("LoadMapData: Invalid client size %dx%d\n", clientSize.x, clientSize.y);
        fflush(stdout);
        return;
    }

    // Set up projection
    osmscout::Magnification magnification;
    magnification.SetMagnification(m_magnification);

    m_projection.Set(osmscout::GeoCoord(m_centerLat, m_centerLon),
                     magnification,
                     /* dpi */ 96.0,
                     clientSize.x,
                     clientSize.y);

    // Set up drawing parameters
    m_drawParameter.SetFontSize(3.0);

    // Clear previous data
    m_mapData.ClearDBData();

    // Load map data following the libosmscout pattern
    std::list<osmscout::TileRef> tiles;
    osmscout::AreaSearchParameter searchParameter;

    m_mapService->LookupTiles(m_projection, tiles);
    printf("LoadMapData: Found %zu tiles for center=(%.4f,%.4f) mag=%.1f\n",
           tiles.size(), m_centerLat, m_centerLon, m_magnification);
    fflush(stdout);

    m_mapService->LoadMissingTileData(searchParameter, *m_styleConfig, tiles);
    m_mapService->AddTileDataToMapData(tiles, m_mapData);
    m_mapService->GetGroundTiles(m_projection, m_mapData.groundTiles);

    printf("Loaded map data: %zu nodes, %zu ways, %zu areas\n",
           m_mapData.nodes.size(),
           m_mapData.ways.size(),
           m_mapData.areas.size());
    fflush(stdout);
}

// Coordinate conversion
wxPoint MapPanel::LatLonToScreen(double lat, double lon) const {
    if (m_osmscoutLoaded) {
        // Use proper OSMScout projection
        osmscout::Vertex2D pixel;
        m_projection.GeoToPixel(osmscout::GeoCoord(lat, lon), pixel);
        return wxPoint(static_cast<int>(pixel.GetX()), static_cast<int>(pixel.GetY()));
    }

    // Fallback: simple Mercator-like projection
    wxSize clientSize = GetClientSize();
    double x = (lon - m_centerLon) * (clientSize.x * m_magnification / 64000.0) / 360.0 + clientSize.x / 2.0;
    double y = (m_centerLat - lat) * (clientSize.y * m_magnification / 64000.0) / 180.0 + clientSize.y / 2.0;

    return wxPoint(static_cast<int>(x), static_cast<int>(y));
}

void MapPanel::ScreenToLatLon(int x, int y, double& lat, double& lon) const {
    if (m_osmscoutLoaded) {
        // Use proper OSMScout projection
        osmscout::GeoCoord coord;
        m_projection.PixelToGeo(static_cast<double>(x), static_cast<double>(y), coord);
        lat = coord.GetLat();
        lon = coord.GetLon();
        return;
    }

    // Fallback: simple Mercator-like projection
    wxSize clientSize = GetClientSize();
    lon = m_centerLon + (x - clientSize.x / 2.0) * 360.0 / (clientSize.x * m_magnification / 64000.0);
    lat = m_centerLat - (y - clientSize.y / 2.0) * 180.0 / (clientSize.y * m_magnification / 64000.0);
}

// UI helpers
void MapPanel::ShowContextMenu(const wxPoint& pos) {
    wxMenu menu;
    menu.Append(wxID_ANY, "Zoom In");
    menu.Append(wxID_ANY, "Zoom Out");
    menu.AppendSeparator();
    menu.Append(wxID_ANY, "Zoom to Track");
    menu.Append(wxID_ANY, "Reset View");

    PopupMenu(&menu, pos);
}

void MapPanel::UpdateStatusText() {
    // TODO: Update status bar with current zoom level, coordinates, etc.
}
