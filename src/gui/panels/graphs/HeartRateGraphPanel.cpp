#include "HeartRateGraphPanel.hpp"
#include <wx/graphics.h>
#include <algorithm>
#include <iostream>

#if defined(__AVX512F__) && defined(__AVX512DQ__)
#include <immintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

HeartRateGraphPanel::HeartRateGraphPanel(wxWindow* parent)
    : TimeSeriesGraphPanel(parent)
{
}

void HeartRateGraphPanel::SetHRZones(const std::vector<HRZone>& zones) {
    m_zones = zones;
    InvalidateCache();
}

void HeartRateGraphPanel::DrawGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    if (!m_data || !m_data->hasData()) {
        return;
    }

    // For Phase 1: Draw simple graph (Phase 2 will add zone coloring)
    if (HasZonesConfigured()) {
        DrawZonedGraph(gc, plotArea);
    } else {
        DrawSimpleGraph(gc, plotArea);
    }
}

void HeartRateGraphPanel::DrawSimpleGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    // Get HR range
    uint8_t minHR, maxHR;
    m_data->getHeartRateRange(minHR, maxHR);

    if (maxHR == 0) {
        return;  // No heart rate data
    }

    // Add 10% padding to min/max
    double padding = (maxHR - minHR) * 0.1;
    double displayMin = std::max(0.0, minHR - padding);
    double displayMax = maxHR + padding;

    // Create path for filled area
    wxGraphicsPath path = gc->CreatePath();
    bool pathStarted = false;
    int firstX = 0, lastX = 0;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasHeartRate()) {
            // Invalid value: close current path segment
            if (pathStarted) {
                if (m_displayMode == GraphDisplayMode::FILLED) {
                    // Close to X-axis
                    path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
                    path.AddLineToPoint(firstX, plotArea.y + plotArea.height);
                    path.CloseSubpath();
                    gc->SetBrush(wxBrush(GetPrimaryColor()));
                    gc->FillPath(path);
                }
                // Draw line on top
                gc->SetPen(wxPen(GetPrimaryColor(), 2));
                gc->StrokePath(path);

                path = gc->CreatePath();
                pathStarted = false;
            }
            continue;
        }

        // Valid value: add to path
        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);
        wxPoint screenPt = DataToScreen(timeFromStart, point.heartRate, plotArea, displayMin, displayMax);

        if (!pathStarted) {
            if (m_displayMode == GraphDisplayMode::FILLED) {
                // Start from X-axis
                path.MoveToPoint(screenPt.x, plotArea.y + plotArea.height);
                path.AddLineToPoint(screenPt.x, screenPt.y);
                firstX = screenPt.x;
            } else {
                path.MoveToPoint(screenPt.x, screenPt.y);
            }
            pathStarted = true;
        } else {
            path.AddLineToPoint(screenPt.x, screenPt.y);
        }
        lastX = screenPt.x;
    }

    // Draw final segment
    if (pathStarted) {
        if (m_displayMode == GraphDisplayMode::FILLED) {
            path.AddLineToPoint(lastX, plotArea.y + plotArea.height);
            path.CloseSubpath();
            gc->SetBrush(wxBrush(GetPrimaryColor()));
            gc->FillPath(path);
        }
        gc->SetPen(wxPen(GetPrimaryColor(), 2));
        gc->StrokePath(path);
    }
}

void HeartRateGraphPanel::DrawZonedGraph(wxGraphicsContext* gc, const wxRect& plotArea) {
    // Get HR range for Y-axis scaling
    uint8_t minHR, maxHR;
    m_data->getHeartRateRange(minHR, maxHR);

    if (maxHR == 0) {
        return;  // No heart rate data
    }

    // Add 10% padding to min/max
    double padding = (maxHR - minHR) * 0.1;
    double displayMin = std::max(0.0, minHR - padding);
    double displayMax = maxHR + padding;

    // Track current zone and path
    wxGraphicsPath currentPath = gc->CreatePath();
    HRZone currentZone = {0, 0, *wxBLACK, ""};
    bool pathStarted = false;
    int firstX = 0, lastX = 0;

    for (size_t i = 0; i < m_data->size(); ++i) {
        const auto& point = m_data->points[i];

        if (!point.hasHeartRate()) {
            // Invalid value: close current path segment
            if (pathStarted) {
                if (m_displayMode == GraphDisplayMode::FILLED) {
                    // Close to X-axis and fill
                    currentPath.AddLineToPoint(lastX, plotArea.y + plotArea.height);
                    currentPath.AddLineToPoint(firstX, plotArea.y + plotArea.height);
                    currentPath.CloseSubpath();
                    gc->SetBrush(wxBrush(currentZone.color));
                    gc->FillPath(currentPath);
                }
                // Draw line on top
                gc->SetPen(wxPen(currentZone.color, 2));
                gc->StrokePath(currentPath);

                currentPath = gc->CreatePath();
                pathStarted = false;
            }
            continue;
        }

        // Get zone for current HR
        HRZone zone = GetZoneForBpm(point.heartRate);
        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);
        wxPoint screenPt = DataToScreen(timeFromStart, point.heartRate, plotArea, displayMin, displayMax);

        // Check if zone changed
        if (pathStarted && (zone.minBpm != currentZone.minBpm || zone.maxBpm != currentZone.maxBpm)) {
            // Zone changed: close current path
            if (m_displayMode == GraphDisplayMode::FILLED) {
                currentPath.AddLineToPoint(lastX, plotArea.y + plotArea.height);
                currentPath.AddLineToPoint(firstX, plotArea.y + plotArea.height);
                currentPath.CloseSubpath();
                gc->SetBrush(wxBrush(currentZone.color));
                gc->FillPath(currentPath);
            }
            // Draw line on top
            gc->SetPen(wxPen(currentZone.color, 2));
            gc->StrokePath(currentPath);

            // Start new path for new zone
            currentPath = gc->CreatePath();
            pathStarted = false;
        }

        // Add point to current path
        if (!pathStarted) {
            currentZone = zone;
            if (m_displayMode == GraphDisplayMode::FILLED) {
                // Start from X-axis
                currentPath.MoveToPoint(screenPt.x, plotArea.y + plotArea.height);
                currentPath.AddLineToPoint(screenPt.x, screenPt.y);
                firstX = screenPt.x;
            } else {
                currentPath.MoveToPoint(screenPt.x, screenPt.y);
            }
            pathStarted = true;
        } else {
            currentPath.AddLineToPoint(screenPt.x, screenPt.y);
        }
        lastX = screenPt.x;
    }

    // Draw final segment
    if (pathStarted) {
        if (m_displayMode == GraphDisplayMode::FILLED) {
            currentPath.AddLineToPoint(lastX, plotArea.y + plotArea.height);
            currentPath.CloseSubpath();
            gc->SetBrush(wxBrush(currentZone.color));
            gc->FillPath(currentPath);
        }
        gc->SetPen(wxPen(currentZone.color, 2));
        gc->StrokePath(currentPath);
    }
}

HRZone HeartRateGraphPanel::GetZoneForBpm(uint8_t bpm) const {
    for (const auto& zone : m_zones) {
        if (bpm >= zone.minBpm && bpm < zone.maxBpm) {
            return zone;
        }
    }
    // Return last zone if BPM exceeds all thresholds
    if (!m_zones.empty()) {
        return m_zones.back();
    }
    // Fallback
    return {0, 255, GetPrimaryColor(), "Unknown"};
}

wxString HeartRateGraphPanel::GetTooltipText(size_t dataIndex) const {
    if (!m_data || dataIndex >= m_data->size()) {
        return wxEmptyString;
    }

    const auto& point = m_data->points[dataIndex];

    if (!point.hasHeartRate()) {
        return wxEmptyString;
    }

    // Calculate time offset
    time_t timeOffset = point.timestamp - m_data->startTimestamp;
    int hours = timeOffset / 3600;
    int minutes = (timeOffset % 3600) / 60;
    int seconds = timeOffset % 60;

    wxString timeStr;
    if (hours > 0) {
        timeStr = wxString::Format("%d:%02d:%02d", hours, minutes, seconds);
    } else {
        timeStr = wxString::Format("%d:%02d", minutes, seconds);
    }

    wxString zoneInfo;
    if (HasZonesConfigured()) {
        HRZone zone = GetZoneForBpm(point.heartRate);
        zoneInfo = wxString::Format(" (%s)", zone.name);
    }

    return wxString::Format("%s - %d BPM%s", timeStr, point.heartRate, zoneInfo);
}

void HeartRateGraphPanel::GetDataRange(double& minValue, double& maxValue) const {
    if (!m_data || !m_data->hasData()) {
        minValue = 0;
        maxValue = 220;  // Default max HR
        return;
    }

    uint8_t minHR, maxHR;
    m_data->getHeartRateRange(minHR, maxHR);

    if (maxHR == 0) {
        minValue = 0;
        maxValue = 220;
        return;
    }

    // Add 10% padding to min/max
    double padding = (maxHR - minHR) * 0.1;
    minValue = std::max(0.0, minHR - padding);
    maxValue = maxHR + padding;
}

double HeartRateGraphPanel::CalculateAverageInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    // Collect valid HR values in range
    std::vector<uint8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasHeartRate()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.heartRate);
        }
    }

    if (values.empty()) {
        return 0;
    }

    const size_t size = values.size();
    const uint8_t* data = values.data();

#if defined(__AVX512F__) && defined(__AVX512DQ__)
    // AVX512 optimized version for uint8_t -> float
    if (size >= 16) {
        std::cout << "[HR AVG] Using AVX512 intrinsics for " << size << " values\n";
        __m512 avg_vec = _mm512_setzero_ps();
        __m512i count_vec = _mm512_set1_epi32(0);

        size_t i = 0;
        for (; i + 16 <= size; i += 16) {
            // Load 16 uint8_t values (128 bits)
            __m128i data_vec_u8 = _mm_loadu_si128((__m128i*)&data[i]);

            // Convert uint8_t to int32 (16 values -> 16 int32)
            __m512i data_vec = _mm512_cvtepu8_epi32(data_vec_u8);

            // Convert int32 to float
            __m512 values = _mm512_cvtepi32_ps(data_vec);

            // Increment counter: count = [i+1, i+2, ..., i+16]
            count_vec = _mm512_add_epi32(count_vec, _mm512_set1_epi32(1));

            // Incremental average: avg += (value - avg) / count
            __m512 diff = _mm512_sub_ps(values, avg_vec);
            __m512 count_float = _mm512_cvtepi32_ps(count_vec);
            __m512 delta = _mm512_div_ps(diff, count_float);
            avg_vec = _mm512_add_ps(avg_vec, delta);
        }

        // Reduce 16 averages to single average
        const float one_sixteenth = 1.0f / 16.0f;
        __m512 scale = _mm512_set1_ps(one_sixteenth);
        float avg = _mm512_reduce_add_ps(_mm512_mul_ps(avg_vec, scale));

        // Handle remainder with scalar code
        if (i < size) {
            for (; i < size; i++) {
                avg += (data[i] - avg) / (i + 1);
            }
        }

        return avg;
    }
#elif defined(__ARM_NEON)
    // ARM NEON optimized version for uint8_t -> float
    if (size >= 8) {
        std::cout << "[HR AVG] Using ARM NEON intrinsics for " << size << " values\n";
        float32x4_t avg_vec = vdupq_n_f32(0.0f);
        uint32x4_t count_vec = vdupq_n_u32(0);

        size_t i = 0;
        for (; i + 8 <= size; i += 8) {
            // Load 8 uint8_t values
            uint8x8_t data_vec_u8 = vld1_u8(&data[i]);

            // Convert to uint16, then split into two uint32x4
            uint16x8_t data_vec_u16 = vmovl_u8(data_vec_u8);
            uint16x4_t low = vget_low_u16(data_vec_u16);
            uint16x4_t high = vget_high_u16(data_vec_u16);

            uint32x4_t data_low = vmovl_u16(low);
            uint32x4_t data_high = vmovl_u16(high);

            // Convert to float and process both halves
            float32x4_t values_low = vcvtq_f32_u32(data_low);
            float32x4_t values_high = vcvtq_f32_u32(data_high);

            // Process low half
            count_vec = vaddq_u32(count_vec, vdupq_n_u32(1));
            float32x4_t diff_low = vsubq_f32(values_low, avg_vec);
            float32x4_t count_float = vcvtq_f32_u32(count_vec);
            float32x4_t delta_low = vdivq_f32(diff_low, count_float);
            avg_vec = vaddq_f32(avg_vec, delta_low);

            // Process high half
            count_vec = vaddq_u32(count_vec, vdupq_n_u32(1));
            float32x4_t diff_high = vsubq_f32(values_high, avg_vec);
            count_float = vcvtq_f32_u32(count_vec);
            float32x4_t delta_high = vdivq_f32(diff_high, count_float);
            avg_vec = vaddq_f32(avg_vec, delta_high);
        }

        // Reduce 4 averages to single average
        const float one_fourth = 0.25f;
        float32x4_t scale = vdupq_n_f32(one_fourth);
        float avg = vaddvq_f32(vmulq_f32(avg_vec, scale));

        // Handle remainder
        if (i < size) {
            for (; i < size; i++) {
                avg += (data[i] - avg) / (i + 1);
            }
        }

        return avg;
    }
#endif

    // Scalar fallback using incremental averaging (avoids overflow)
    std::cout << "[HR AVG] Using scalar fallback for " << size << " values\n";
    float avg = 0.0f;
    for (size_t i = 0; i < size; i++) {
        avg += (data[i] - avg) / (i + 1);
    }

    return avg;
}

double HeartRateGraphPanel::CalculateMedianInRange(double startTime, double endTime) const {
    if (!m_data || !m_data->hasData()) {
        return 0;
    }

    std::vector<uint8_t> values;
    values.reserve(m_data->size());

    for (const auto& point : m_data->points) {
        if (!point.hasHeartRate()) {
            continue;
        }

        double timeFromStart = static_cast<double>(point.timestamp - m_data->startTimestamp);

        if (timeFromStart >= startTime && timeFromStart <= endTime) {
            values.push_back(point.heartRate);
        }
    }

    if (values.empty()) {
        return 0;
    }

    // Sort to find median
    std::sort(values.begin(), values.end());

    size_t n = values.size();
    if (n % 2 == 0) {
        // Even number of values: average of two middle values
        return (values[n / 2 - 1] + values[n / 2]) / 2.0;
    } else {
        // Odd number of values: middle value
        return values[n / 2];
    }
}

bool HeartRateGraphPanel::HasValidData() const {
    if (!m_data || !m_data->hasData()) {
        return false;
    }

    // Check if any point has valid heart rate
    for (const auto& point : m_data->points) {
        if (point.hasHeartRate()) {
            return true;
        }
    }

    return false;
}
