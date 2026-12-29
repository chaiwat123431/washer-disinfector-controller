#include "core/CycleRecord.h"

#include <cmath>
#include <cstdio>

namespace wdc {

namespace {

constexpr const char* kPhaseNames[kRecordPhaseCount] = {
    "doorLocked", "preWash", "wash", "rinse", "thermalDisinfection", "drying",
};

class JsonWriter {
public:
    JsonWriter(char* buffer, std::size_t size) : buffer_(buffer), size_(size) {}

    void raw(const char* text) {
        for (const char* c = text; *c != '\0'; ++c) {
            put(*c);
        }
    }

    void key(const char* name) {
        if (needsComma_) {
            put(',');
        }
        string(name);
        put(':');
        needsComma_ = false;
    }

    void beginObject() {
        if (needsComma_) {
            put(',');
        }
        put('{');
        needsComma_ = false;
    }

    void endObject() {
        put('}');
        needsComma_ = true;
    }

    void string(const char* text) {
        put('"');
        for (const char* c = text; *c != '\0'; ++c) {
            escaped(*c);
        }
        put('"');
        needsComma_ = true;
    }

    void nullValue() {
        raw("null");
        needsComma_ = true;
    }

    void integer(long long value) { formatted("%lld", value); }

    void unsignedInteger(unsigned long long value) { formatted("%llu", value); }

    void number(double value) {
        if (!std::isfinite(value)) {
            nullValue();
            return;
        }
        formatted("%.2f", value);
    }

    JsonResult finish() {
        if (failed_ || length_ >= size_) {
            if (size_ > 0) {
                buffer_[0] = '\0';
            }
            return {false, 0};
        }
        buffer_[length_] = '\0';
        return {true, length_};
    }

private:
    template <typename T>
    void formatted(const char* format, T value) {
        char text[64];
        const int n = std::snprintf(text, sizeof text, format, value);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof text) {
            failed_ = true;
            return;
        }
        raw(text);
        needsComma_ = true;
    }

    void escaped(char c) {
        switch (c) {
        case '"':
            raw("\\\"");
            return;
        case '\\':
            raw("\\\\");
            return;
        case '\n':
            raw("\\n");
            return;
        case '\r':
            raw("\\r");
            return;
        case '\t':
            raw("\\t");
            return;
        default:
            break;
        }
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20) {
            char text[8];
            std::snprintf(text, sizeof text, "\\u%04x", static_cast<unsigned>(byte));
            raw(text);
            return;
        }
        put(c);
    }

    // Keeps one byte free for the terminating zero.
    void put(char c) {
        if (length_ + 1 >= size_) {
            failed_ = true;
            return;
        }
        buffer_[length_++] = c;
    }

    char* buffer_;
    std::size_t size_;
    std::size_t length_ = 0;
    bool failed_ = false;
    bool needsComma_ = false;
};

void writeEpoch(JsonWriter& json, const char* name, std::int64_t epochS) {
    json.key(name);
    if (epochS > 0) {
        json.integer(epochS);
    } else {
        json.nullValue();
    }
}

}  // namespace

JsonResult writeCycleRecordJson(const CycleRecord& record, char* buffer, std::size_t bufferSize) {
    JsonWriter json(buffer, bufferSize);

    json.beginObject();
    json.key("schemaVersion");
    json.integer(CycleRecord::kSchemaVersion);
    json.key("cycleId");
    json.string(record.cycleId);
    json.key("machineId");
    json.string(record.machineId);
    json.key("programName");
    json.string(record.programName);
    writeEpoch(json, "startEpochS", record.startEpochS);
    writeEpoch(json, "endEpochS", record.endEpochS);
    json.key("durationMs");
    json.unsignedInteger(record.durationMs);

    json.key("phases");
    json.beginObject();
    for (std::size_t i = 0; i < kRecordPhaseCount; ++i) {
        const PhaseTimes& phase = record.phases[i];
        json.key(kPhaseNames[i]);
        if (!phase.entered) {
            json.nullValue();
            continue;
        }
        json.beginObject();
        json.key("startMs");
        json.unsignedInteger(phase.startMs);
        json.key("endMs");
        json.unsignedInteger(phase.endMs);
        json.endObject();
    }
    json.endObject();

    json.key("minTemperatureC");
    json.number(record.minTemperatureC);
    json.key("maxTemperatureC");
    json.number(record.maxTemperatureC);
    json.key("a0");
    json.number(record.a0);
    json.key("result");
    json.string(record.result == CycleResult::Pass ? "PASS" : "FAIL");
    json.key("faultCode");
    if (const char* name = faultCodeName(record.faultCode)) {
        json.string(name);
    } else {
        json.nullValue();
    }
    json.endObject();

    return json.finish();
}

}  // namespace wdc
