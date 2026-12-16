// FIT synthesizer for test-core-snapshot.cpp (binary-writer.hpp and binary-mapper.hpp
// both define FitFileHeader, so they cannot be included in one translation unit).

#include "binary-builder.hpp"
#include "binary-writer.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <sstream>

using namespace darauble;
namespace fs = std::filesystem;

constexpr uint64_t T0 = 1766411799ULL;  // 2025-12-22 15:56:39 local (EET)
constexpr int N = 121;

// Heart rate 64..82, stress 27..38, respiration 16/17, Pulse Ox 255 for 6 s then 95..100.
uint64_t hrAt(int i) { return 64 + static_cast<uint64_t>(9 + 9 * std::sin(i / 12.0)); }
uint64_t stressAt(int i) { return 27 + (i * 11) / (N - 1); }
uint64_t respAt(int i) { return (i / 30) % 2 ? 16 : 17; }
uint64_t spo2At(int i) { return i < 6 ? 255 : (i < 10 ? 95 + (i - 6) : 100); }

class SnapshotFile : public BinaryBuilder {
public:
    SnapshotFile(BinaryWriter& w, uint64_t sport) : BinaryBuilder(w), m_sport(sport) {}

    void createMessages() override {
        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
        definitionMessage("record", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("+spo2", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("current_stress", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("enhanced_respiration_rate", FIT_BASE_TYPE_UINT16);
        definitionMessage("session", 2)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("avg_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("max_heart_rate", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("enhanced_avg_respiration_rate", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("enhanced_max_respiration_rate", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("enhanced_min_respiration_rate", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("avg_spo2", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("avg_stress", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("sdrr_hrv", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("rmssd_hrv", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("+max_stress", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("+min_spo2", FIT_BASE_TYPE_UINT8)
            .addFieldDefinition("+max_spo2", FIT_BASE_TYPE_UINT8);

        newDataMessage("file_id")
            .setField("type", static_cast<uint64_t>(4))
            .setField("manufacturer", static_cast<uint64_t>(1))
            .setField("time_created", T0);

        for (int i = 0; i < N; i++) {
            newDataMessage("record")
                .setField("timestamp", T0 + i)
                .setField("heart_rate", hrAt(i))
                .setField("+spo2", spo2At(i))
                .setField("current_stress", stressAt(i) * 100)
                .setField("enhanced_respiration_rate", respAt(i) * 100);
        }

        newDataMessage("session")
            .setField("timestamp", T0)
            .setField("start_time", T0)
            .setField("total_elapsed_time", static_cast<uint64_t>(120120))
            .setField("total_timer_time", static_cast<uint64_t>(120120))
            .setField("sport", m_sport)
            .setField("sub_sport", static_cast<uint64_t>(0))
            .setField("avg_heart_rate", static_cast<uint64_t>(70))
            .setField("max_heart_rate", static_cast<uint64_t>(82))
            .setField("enhanced_avg_respiration_rate", static_cast<uint64_t>(1675))
            .setField("enhanced_max_respiration_rate", static_cast<uint64_t>(1700))
            .setField("enhanced_min_respiration_rate", static_cast<uint64_t>(1600))
            .setField("avg_spo2", static_cast<uint64_t>(100))
            .setField("avg_stress", static_cast<uint64_t>(32))
            .setField("sdrr_hrv", static_cast<uint64_t>(75))
            .setField("rmssd_hrv", static_cast<uint64_t>(46))
            .setField("+max_stress", static_cast<uint64_t>(38))
            .setField("+min_spo2", static_cast<uint64_t>(95))
            .setField("+max_spo2", static_cast<uint64_t>(100));
    }

private:
    uint64_t m_sport;
};

void makeSnapshotFit(const fs::path& path, uint64_t sport) {
    std::streambuf* saved = std::cout.rdbuf();
    std::ostringstream sink;
    std::cout.rdbuf(sink.rdbuf());
    {
        BinaryWriter w;
        SnapshotFile b(w, sport);
        b.build();
        w.save(path);
    }
    std::cout.rdbuf(saved);
}

