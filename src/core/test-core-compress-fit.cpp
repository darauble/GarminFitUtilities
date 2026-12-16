// FIT synthesizer for test-core-compress (kept apart: binary-writer.hpp and
// binary-mapper.hpp both define FitFileHeader).

#include "binary-builder.hpp"
#include "binary-writer.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

using namespace darauble;
namespace fs = std::filesystem;

// file_id, 600 records (1 Hz), one running session.
class WalkActivity : public BinaryBuilder {
public:
    explicit WalkActivity(BinaryWriter& w, uint64_t t0) : BinaryBuilder(w), m_t0(t0) {}

    void createMessages() override {
        definitionMessage("file_id", 0)
            .addFieldDefinition("type", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("manufacturer", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("product", FIT_BASE_TYPE_UINT16)
            .addFieldDefinition("time_created", FIT_BASE_TYPE_UINT32);
        definitionMessage("record", 1)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("position_lat", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("position_long", FIT_BASE_TYPE_SINT32)
            .addFieldDefinition("distance", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("heart_rate", FIT_BASE_TYPE_UINT8);
        definitionMessage("session", 2)
            .addFieldDefinition("timestamp", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("start_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("sub_sport", FIT_BASE_TYPE_ENUM)
            .addFieldDefinition("total_elapsed_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_timer_time", FIT_BASE_TYPE_UINT32)
            .addFieldDefinition("total_distance", FIT_BASE_TYPE_UINT32);

        const uint64_t n = 600;
        newDataMessage("file_id")
            .setField("type", static_cast<uint64_t>(4))
            .setField("manufacturer", static_cast<uint64_t>(1))
            .setField("product", static_cast<uint64_t>(4575))
            .setField("time_created", m_t0);
        for (uint64_t i = 0; i < n; i++) {
            newDataMessage("record")
                .setField("timestamp", m_t0 + i)
                .setField("position_lat", static_cast<int64_t>(652000000 + i * 37))
                .setField("position_long", static_cast<int64_t>(301000000 + i * 53))
                .setField("distance", i * 300)
                .setField("heart_rate", static_cast<uint64_t>(120 + (i % 30)));
        }
        newDataMessage("session")
            .setField("timestamp", m_t0 + n - 1)
            .setField("start_time", m_t0)
            .setField("sport", static_cast<uint64_t>(1))
            .setField("sub_sport", static_cast<uint64_t>(0))
            .setField("total_elapsed_time", (n - 1) * 1000)
            .setField("total_timer_time", (n - 1) * 1000)
            .setField("total_distance", (n - 1) * 300);
    }

private:
    uint64_t m_t0;
};

std::vector<uint8_t> makeFitBytes(uint64_t t0) {
    std::streambuf* saved = std::cout.rdbuf();
    std::ostringstream sink;
    std::cout.rdbuf(sink.rdbuf());
    BinaryWriter w;
    {
        WalkActivity b(w, t0);
        b.build();
    }
    fs::path tmp = fs::temp_directory_path() / ("test-core-compress-" + std::to_string(::getpid()) + ".fit");
    w.save(tmp);
    std::cout.rdbuf(saved);
    std::ifstream in(tmp, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    fs::remove(tmp);
    return bytes;
}

