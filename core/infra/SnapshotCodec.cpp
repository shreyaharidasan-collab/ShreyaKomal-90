#include "infra/SnapshotCodec.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

namespace cooling {
namespace {

constexpr const char* kMagic = "COOLINGSIM-STATE";

// FNV-1a over the text of every line before the checksum line. It catches accidental damage,
// such as a changed digit that would still look like a valid number; it is not a security measure.
std::string checksumOf(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ULL;
    for (const char ch : text) {
        hash ^= static_cast<unsigned char>(ch);
        hash *= 1099511628211ULL;
    }
    char buffer[17];
    std::snprintf(buffer, sizeof buffer, "%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

// ---- writing -------------------------------------------------------------------------

// Strings are percent-encoded so every record stays one line of space-separated tokens.
std::string encode(const std::string& text) {
    if (text.empty()) {
        return "~";
    }
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        const bool safe = std::isalnum(c) != 0 || c == '_' || c == '-' || c == '.' || c == ':';
        if (safe) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

std::string num(double value) {
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.17g", value);
    return buffer;
}

std::string optNum(const std::optional<double>& value) {
    return value ? num(*value) : "-";
}

}  // namespace

std::string encodeSnapshot(const DataCenterSnapshot& s) {
    std::ostringstream out;
    out << kMagic << ' ' << s.version << '\n';
    out << "clock " << num(s.nowSeconds) << '\n';
    out << "policy " << encode(s.throttlingPolicy) << '\n';
    out << "failover " << encode(s.failoverStrategy) << '\n';
    out << "zones " << s.zones.size() << '\n';
    for (const ZoneData& z : s.zones) {
        const ZoneConfig& c = z.config;
        const ZoneRuntimeState& r = z.runtime;
        out << "zone " << encode(z.id) << ' ' << num(c.warningThresholdC) << ' ' << num(c.criticalThresholdC)
            << ' ' << num(c.setpointC) << ' ' << num(c.warningWindowS) << ' ' << num(c.breachWindowS) << ' '
            << num(c.recoveryWindowS) << ' ' << num(c.thermalMassKjPerC) << ' ' << num(c.leakKwPerC) << ' '
            << num(c.throttleFactor) << ' ' << num(c.sensorFallbackMarginC) << ' ' << static_cast<int>(r.state)
            << ' ' << num(r.temperatureC) << ' ' << num(r.observedC) << ' ' << num(r.lastSafeC) << ' '
            << (r.sensorDegraded ? 1 : 0) << ' ' << num(r.migratedInKw) << ' ' << num(r.migratedOutKw) << ' '
            << (r.failoverPending ? 1 : 0) << ' ' << optNum(r.warnSince) << ' ' << optNum(r.critSince) << ' '
            << optNum(r.belowWarnSince) << ' ' << z.racks.size() << ' ' << z.units.size() << '\n';
        for (const RackData& rack : z.racks) {
            out << "rack " << encode(rack.id) << ' ' << encode(rack.workloadType) << ' ' << num(rack.utilization)
                << ' ' << num(rack.throttleFactor) << '\n';
        }
        for (const UnitData& unit : z.units) {
            out << "unit " << encode(unit.id) << ' ' << encode(unit.type) << ' ' << num(unit.capacityKw) << ' '
                << static_cast<int>(unit.status) << '\n';
        }
    }
    out << "transfers " << s.transfers.size() << '\n';
    for (const TransferData& t : s.transfers) {
        out << "transfer " << encode(t.sourceZoneId) << ' ' << encode(t.targetZoneId) << ' ' << num(t.loadKw) << '\n';
    }
    out << "maintenance " << s.maintenance.size() << '\n';
    for (const MaintenanceData& m : s.maintenance) {
        out << "maint " << encode(m.unitId) << ' ' << encode(m.technician) << ' ' << num(m.completedAtSeconds) << '\n';
    }
    out << "incidents " << s.incidents.size() << '\n';
    for (const IncidentEvent& e : s.incidents) {
        out << "incident " << static_cast<int>(e.type) << ' ' << num(e.timestampSeconds) << ' ' << encode(e.zoneId)
            << ' ' << encode(e.description) << '\n';
    }
    const std::string body = out.str();
    return body + "CHECKSUM " + checksumOf(body) + "\nEND\n";
}

namespace {

// ---- reading -------------------------------------------------------------------------

class Parser {
public:
    explicit Parser(const std::string& text) {
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            raw_.push_back(line);
            lines_.push_back(split(line));
        }
    }

    // The CHECKSUM record covers every line before it, so a damaged value is caught even when
    // the damaged text still looks like a valid number.
    void expectChecksum() {
        const std::size_t checksumLine = index_;
        const std::vector<std::string>& tokens = next("CHECKSUM", 2);
        std::string covered;
        for (std::size_t i = 0; i < checksumLine; ++i) {
            covered += raw_[i] + '\n';
        }
        if (tokens[1] != checksumOf(covered)) {
            fail("the checksum does not match, so the file was changed or damaged");
        }
    }

    // Returns the next record, which must start with the given keyword and have `count` tokens.
    const std::vector<std::string>& next(const char* keyword, std::size_t count) {
        if (index_ >= lines_.size()) {
            fail("the file ends early (expected '" + std::string(keyword) + "')");
        }
        const std::vector<std::string>& tokens = lines_[index_++];
        if (tokens.empty() || tokens[0] != keyword || tokens.size() != count) {
            fail("expected a '" + std::string(keyword) + "' record");
        }
        return tokens;
    }

    std::size_t count(const char* keyword) {
        return toSize(next(keyword, 2)[1]);
    }

    void expectEnd() {
        next("END", 1);
        if (index_ != lines_.size()) {
            fail("unexpected data after the end marker");
        }
    }

    [[noreturn]] void fail(const std::string& what) const {
        throw StoreError("The save file is damaged (line " + std::to_string(index_) + "): " + what);
    }

    double toDouble(const std::string& token) const {
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (token.empty() || end != token.c_str() + token.size() || !std::isfinite(value)) {
            fail("'" + token + "' is not a number");
        }
        return value;
    }

    std::optional<double> toOptional(const std::string& token) const {
        return token == "-" ? std::nullopt : std::optional<double>(toDouble(token));
    }

    std::size_t toSize(const std::string& token) const {
        const double value = toDouble(token);
        if (value < 0 || value != std::floor(value) || value > 1e6) {
            fail("'" + token + "' is not a valid count");
        }
        return static_cast<std::size_t>(value);
    }

    int toEnum(const std::string& token, int maxValue) const {
        const double value = toDouble(token);
        if (value < 0 || value > maxValue || value != std::floor(value)) {
            fail("'" + token + "' is not a valid value");
        }
        return static_cast<int>(value);
    }

    bool toFlag(const std::string& token) const {
        return toEnum(token, 1) == 1;
    }

    std::string toText(const std::string& token) const {
        if (token == "~") {
            return {};
        }
        std::string out;
        for (std::size_t i = 0; i < token.size(); ++i) {
            if (token[i] != '%') {
                out += token[i];
                continue;
            }
            if (i + 2 >= token.size()) {
                fail("bad text escape");
            }
            const std::string digits = token.substr(i + 1, 2);
            char* end = nullptr;
            const long code = std::strtol(digits.c_str(), &end, 16);
            if (end != digits.c_str() + 2) {
                fail("bad text escape");
            }
            out += static_cast<char>(code);
            i += 2;
        }
        return out;
    }

private:
    static std::vector<std::string> split(const std::string& line) {
        std::vector<std::string> tokens;
        std::istringstream in(line);
        std::string token;
        while (in >> token) {
            tokens.push_back(token);
        }
        return tokens;
    }

    std::vector<std::string> raw_;
    std::vector<std::vector<std::string>> lines_;
    std::size_t index_ = 0;
};

}  // namespace

DataCenterSnapshot decodeSnapshot(const std::string& text) {
    Parser p(text);
    DataCenterSnapshot s;

    const auto& header = p.next(kMagic, 2);
    s.version = p.toEnum(header[1], 1000000);
    if (s.version != kSnapshotVersion) {
        throw StoreError("This save file is version " + std::to_string(s.version) +
                         " but this program reads version " + std::to_string(kSnapshotVersion));
    }
    s.nowSeconds = p.toDouble(p.next("clock", 2)[1]);
    s.throttlingPolicy = p.toText(p.next("policy", 2)[1]);
    s.failoverStrategy = p.toText(p.next("failover", 2)[1]);

    const std::size_t zoneCount = p.count("zones");
    for (std::size_t i = 0; i < zoneCount; ++i) {
        const auto& t = p.next("zone", 25);
        ZoneData z;
        z.id = p.toText(t[1]);
        z.config.warningThresholdC = p.toDouble(t[2]);
        z.config.criticalThresholdC = p.toDouble(t[3]);
        z.config.setpointC = p.toDouble(t[4]);
        z.config.warningWindowS = p.toDouble(t[5]);
        z.config.breachWindowS = p.toDouble(t[6]);
        z.config.recoveryWindowS = p.toDouble(t[7]);
        z.config.thermalMassKjPerC = p.toDouble(t[8]);
        z.config.leakKwPerC = p.toDouble(t[9]);
        z.config.throttleFactor = p.toDouble(t[10]);
        z.config.sensorFallbackMarginC = p.toDouble(t[11]);
        z.runtime.state = static_cast<ZoneState>(p.toEnum(t[12], 4));
        z.runtime.temperatureC = p.toDouble(t[13]);
        z.runtime.observedC = p.toDouble(t[14]);
        z.runtime.lastSafeC = p.toDouble(t[15]);
        z.runtime.sensorDegraded = p.toFlag(t[16]);
        z.runtime.migratedInKw = p.toDouble(t[17]);
        z.runtime.migratedOutKw = p.toDouble(t[18]);
        z.runtime.failoverPending = p.toFlag(t[19]);
        z.runtime.warnSince = p.toOptional(t[20]);
        z.runtime.critSince = p.toOptional(t[21]);
        z.runtime.belowWarnSince = p.toOptional(t[22]);
        const std::size_t rackCount = p.toSize(t[23]);
        const std::size_t unitCount = p.toSize(t[24]);
        for (std::size_t r = 0; r < rackCount; ++r) {
            const auto& rt = p.next("rack", 5);
            z.racks.push_back({p.toText(rt[1]), p.toText(rt[2]), p.toDouble(rt[3]), p.toDouble(rt[4])});
        }
        for (std::size_t u = 0; u < unitCount; ++u) {
            const auto& ut = p.next("unit", 5);
            z.units.push_back({p.toText(ut[1]), p.toText(ut[2]), p.toDouble(ut[3]),
                               static_cast<UnitStatus>(p.toEnum(ut[4], 2))});
        }
        s.zones.push_back(std::move(z));
    }

    const std::size_t transferCount = p.count("transfers");
    for (std::size_t i = 0; i < transferCount; ++i) {
        const auto& t = p.next("transfer", 4);
        s.transfers.push_back({p.toText(t[1]), p.toText(t[2]), p.toDouble(t[3])});
    }
    const std::size_t maintenanceCount = p.count("maintenance");
    for (std::size_t i = 0; i < maintenanceCount; ++i) {
        const auto& t = p.next("maint", 4);
        s.maintenance.push_back({p.toText(t[1]), p.toText(t[2]), p.toDouble(t[3])});
    }
    const std::size_t incidentCount = p.count("incidents");
    for (std::size_t i = 0; i < incidentCount; ++i) {
        const auto& t = p.next("incident", 5);
        s.incidents.push_back({static_cast<IncidentType>(p.toEnum(t[1], 7)), p.toDouble(t[2]),
                               p.toText(t[3]), p.toText(t[4])});
    }
    p.expectChecksum();
    p.expectEnd();
    return s;
}

}  // namespace cooling
