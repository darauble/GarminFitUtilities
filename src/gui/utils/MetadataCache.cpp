#include "MetadataCache.hpp"
#include "../../core/MetadataCache.hpp"
#include "../../core/ActivityDisplayData.hpp"

// The GUI MetadataCache is now a thin adapter over darauble::core::MetadataCache
// so the .meta sidecar format has a single implementation shared with the TUI.
// It converts between the GUI's wxString-based ActivityDisplayData and the core's
// std::string-based one at the boundary.

using namespace darauble;  // so "core::" resolves to darauble::core::

namespace {

core::ActivityDisplayData ToCore(const ActivityDisplayData& g) {
    core::ActivityDisplayData c;
    c.date = g.date.ToStdString(wxConvUTF8);
    c.name = g.name.ToStdString(wxConvUTF8);
    c.sportIcon = g.sportIcon.ToStdString(wxConvUTF8);
    c.sportName = g.sportName.ToStdString(wxConvUTF8);
    c.duration = g.duration.ToStdString(wxConvUTF8);
    c.distance = g.distance.ToStdString(wxConvUTF8);
    c.speedPace = g.speedPace.ToStdString(wxConvUTF8);
    c.heartRate = g.heartRate.ToStdString(wxConvUTF8);
    c.laps = g.laps.ToStdString(wxConvUTF8);
    c.impactLoad = g.impactLoad.ToStdString(wxConvUTF8);
    c.ascent = g.ascent.ToStdString(wxConvUTF8);
    c.descent = g.descent.ToStdString(wxConvUTF8);
    c.met = g.met.ToStdString(wxConvUTF8);
    c.filePath = g.filePath.ToStdString(wxConvUTF8);
    c.fullPath = g.fullPath.ToStdString(wxConvUTF8);
    c.timestamp = g.timestamp;
    c.sport = g.sport;
    c.subSport = g.subSport;
    c.productId = g.productId;
    c.productName = g.productName.ToStdString(wxConvUTF8);
    c.flags = g.flags;
    return c;
}

void FromCore(const core::ActivityDisplayData& c, ActivityDisplayData& g) {
    g.date = wxString::FromUTF8(c.date);
    g.name = wxString::FromUTF8(c.name);
    g.sportIcon = wxString::FromUTF8(c.sportIcon);
    g.sportName = wxString::FromUTF8(c.sportName);
    g.duration = wxString::FromUTF8(c.duration);
    g.distance = wxString::FromUTF8(c.distance);
    g.speedPace = wxString::FromUTF8(c.speedPace);
    g.heartRate = wxString::FromUTF8(c.heartRate);
    g.laps = wxString::FromUTF8(c.laps);
    g.impactLoad = wxString::FromUTF8(c.impactLoad);
    g.ascent = wxString::FromUTF8(c.ascent);
    g.descent = wxString::FromUTF8(c.descent);
    g.met = wxString::FromUTF8(c.met);
    // Note: filePath/fullPath are owned by the caller (not stored in .meta);
    // leave them untouched here.
    g.timestamp = c.timestamp;
    g.sport = c.sport;
    g.subSport = c.subSport;
    g.productId = c.productId;
    g.productName = wxString::FromUTF8(c.productName);
    g.flags = c.flags;
}

std::string ToStd(const wxString& s) { return s.ToStdString(wxConvUTF8); }

}  // namespace

bool MetadataCache::IsCacheValid(const wxString& fitFilePath, bool stampCompressed) {
    return core::MetadataCache::IsCacheValid(ToStd(fitFilePath), stampCompressed);
}

bool MetadataCache::LoadFromCache(const wxString& fitFilePath, ActivityDisplayData& data) {
    core::ActivityDisplayData c;
    if (!core::MetadataCache::LoadFromCache(ToStd(fitFilePath), c)) {
        return false;
    }
    FromCore(c, data);
    return true;
}

bool MetadataCache::SaveToCache(const wxString& fitFilePath, const ActivityDisplayData& data, bool preserveName) {
    return core::MetadataCache::SaveToCache(ToStd(fitFilePath), ToCore(data), preserveName);
}

uint16_t MetadataCache::GetFitChecksum(const wxString& fitFilePath) {
    return core::MetadataCache::GetFitChecksum(ToStd(fitFilePath));
}

wxString MetadataCache::GetMetaFilePath(const wxString& fitFilePath) {
    return wxString::FromUTF8(core::MetadataCache::GetMetaFilePath(ToStd(fitFilePath)));
}
