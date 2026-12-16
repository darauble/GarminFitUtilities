#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
    #include <wx/wx.h>
#endif

#include <vector>

#include "TrackReplacer.hpp"

// A GPS track drawn without a map (equirectangular, north up), with start/end markers
// and a scale bar. An optional background track is drawn dotted gray underneath (e.g.
// the whole GPX track under the part that the records use). The view fits all tracks.
class TrackPreviewPanel : public wxPanel {
public:
    TrackPreviewPanel(wxWindow* parent);

    void SetTracks(const std::vector<darauble::GeoPoint>& main,
                   const std::vector<darauble::GeoPoint>& background = {});
    // Text shown when there is no track.
    void SetMessage(const wxString& message);

private:
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);

    std::vector<darauble::GeoPoint> m_main;
    std::vector<darauble::GeoPoint> m_background;
    wxString m_message;
};
