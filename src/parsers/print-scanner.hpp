#pragma once

#include "binary-scanner.hpp"
#include <unordered_set>
#include <map>
#include <ostream>
#include <string>
#include <vector>

#include <fit.hpp>

namespace darauble {

struct PrintScannerOptions {
    bool offset;  // Show field's offset in the table
    bool raw;     // Show raw numerical values of the fields (don't convert dates and scaled fields)
    bool degrees; // Show coordinates in degrees (all fields that have units as "semicircles")
};

// Write one field's value of a data message to the stream, formatted the same way
// as PrintScanner prints it (scale/offset, date/time, durations, degrees, strings).
// The stream's width/precision state is honoured and left as the value sets it.
void writeFieldValue(std::ostream& os, BinaryMapper& mapper, const FitDefinitionMessage& d,
                     const FitDataMessage& m, const FitFieldDefinition& field,
                     const PrintScannerOptions& options);

// Same as writeFieldValue(), returned as a string, with full precision for
// scaled values (PrintScanner's table keeps the stream's default precision).
std::string formatFieldValue(BinaryMapper& mapper, const FitDefinitionMessage& d,
                             const FitDataMessage& m, const FitFieldDefinition& field,
                             const PrintScannerOptions& options);

class PrintScanner : public BinaryScanner {
protected:
    PrintScannerOptions &options;

    int32_t lastDefinitionIndex;
    std::string lastMessageHeader;
    std::string lastTableLine;
    std::vector<uint16_t> lastFieldWidths;
    std::unordered_set<uint16_t> messageFilter;
    std::unordered_set<uint16_t> fieldFilter;

    // bool showOffset;

    void printHeader(const FitDefinitionMessage& d);
    void printMessage(const FitDefinitionMessage& d, const FitDataMessage& m);
public:
    const std::map<uint8_t, uint32_t> FIT_TYPE_WIDTH = {
        {FIT_BASE_TYPE_ENUM, 3},
        {FIT_BASE_TYPE_SINT8, 4},
        {FIT_BASE_TYPE_UINT8, 3},
        {FIT_BASE_TYPE_SINT16, 6},
        {FIT_BASE_TYPE_UINT16, 5},
        {FIT_BASE_TYPE_SINT32, 11},
        {FIT_BASE_TYPE_UINT32, 10},
        {FIT_BASE_TYPE_STRING, 0},
        {FIT_BASE_TYPE_FLOAT32, 11},
        {FIT_BASE_TYPE_FLOAT64, 31},
        {FIT_BASE_TYPE_UINT8Z, 3},
        {FIT_BASE_TYPE_UINT16Z, 5},
        {FIT_BASE_TYPE_UINT32Z, 10},
        {FIT_BASE_TYPE_BYTE, 3},
        {FIT_BASE_TYPE_SINT64, 20},
        {FIT_BASE_TYPE_UINT64, 20},
        {FIT_BASE_TYPE_UINT64Z, 20},
    };

    PrintScanner(BinaryMapper& _mapper, const std::unordered_set<uint16_t>& _messageFilter, const std::unordered_set<uint16_t>& _fieldFilter, PrintScannerOptions &_options):
        BinaryScanner(_mapper), messageFilter {_messageFilter},
        fieldFilter {_fieldFilter}, lastDefinitionIndex {-1},
        lastMessageHeader {""}, options {_options}
    {}

    static void defaultOptions(PrintScannerOptions &o);

    virtual void reset() override;
    virtual void record(const FitDefinitionMessage& d, const FitDataMessage& m) override;
    virtual void end() override;

    // const std::unordered_set<uint8_t>& messageFilter() const {
    //     return messageFilter;
    // }

    // const std::unordered_set<uint8_t>& fieldFilter() const {
    //     return fieldFilter;
    // }
};

} // namespace darauble
