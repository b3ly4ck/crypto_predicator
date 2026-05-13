// Формат: {"ts":"...","type":"recommendation"|"strategy_signal","data":{...}}

#include "TelemetryLogger.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <nlohmann/json.hpp>

// -----------------------------------------------------------------------------
// Вспомогательные конвертеры enum → строка (только для телеметрии)
// -----------------------------------------------------------------------------

namespace {

std::string action_str(Action a)
{
    switch (a) {
        case Action::Long:  return "LONG";
        case Action::Short: return "SHORT";
        case Action::Flat:  return "FLAT";
    }
    return "FLAT";
}

std::string regime_str(Regime r)
{
    switch (r) {
        case Regime::TrendUp:             return "TrendUp";
        case Regime::TrendDown:           return "TrendDown";
        case Regime::Range:               return "Range";
        case Regime::HighVol:             return "HighVol";
        case Regime::LowLiq:             return "LowLiq";
        case Regime::WyckoffAccumulation: return "WyckoffAccumulation";
        case Regime::WyckoffDistribution: return "WyckoffDistribution";
        case Regime::Warmup:              return "Warmup";
        case Regime::Unknown:             return "Unknown";
    }
    return "Unknown";
}

std::string session_str(SessionTag s)
{
    switch (s) {
        case SessionTag::AsianOpen:   return "AO";
        case SessionTag::LondonOpen:  return "LO";
        case SessionTag::NewYorkOpen: return "NYO";
        case SessionTag::LondonClose: return "LC";
        case SessionTag::OffSession:  return "off";
    }
    return "off";
}

std::string setup_kind_str(SetupKind sk)
{
    switch (sk) {
        case SetupKind::OB:      return "OB";
        case SetupKind::FVG:     return "FVG";
        case SetupKind::BOS:     return "BOS";
        case SetupKind::Sweep:   return "Sweep";
        case SetupKind::PO3:     return "PO3";
        case SetupKind::Range:   return "Range";
        case SetupKind::Unknown: return "Unknown";
    }
    return "Unknown";
}

// Форматировать unix-ms как "YYYY-MM-DDTHH:MM:SSZ"
std::string format_ts_ms(int64_t ms)
{
    const std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday,
                  tm_utc.tm_hour, tm_utc.tm_min, tm_utc.tm_sec);
    return buf;
}

} // namespace

// -----------------------------------------------------------------------------
// TelemetryLogger
// -----------------------------------------------------------------------------

TelemetryLogger::TelemetryLogger(std::string dir) : dir_(std::move(dir)) {}

TelemetryLogger::~TelemetryLogger()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_.is_open()) file_.close();
}

std::string TelemetryLogger::current_date_str()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm_utc{};
#if defined(_WIN32)
    gmtime_s(&tm_utc, &t);
#else
    gmtime_r(&t, &tm_utc);
#endif
    char buf[11];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
                  tm_utc.tm_year + 1900, tm_utc.tm_mon + 1, tm_utc.tm_mday);
    return buf;
}

std::string TelemetryLogger::make_path(const std::string& date_str) const
{
    if (dir_.empty()) return date_str + ".jsonl";
    const char last = dir_.back();
    if (last == '/' || last == '\\')
        return dir_ + date_str + ".jsonl";
    return dir_ + "/" + date_str + ".jsonl";
}

void TelemetryLogger::ensure_file_open()
{
    // Вызывается с захваченным mutex_
    const std::string today = current_date_str();
    if (today == current_date_ && file_.is_open()) return;

    if (file_.is_open()) file_.close();
    current_date_ = today;

    const std::string path = make_path(today);
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());

    // Append mode: повторный запуск дописывает, не перезаписывает
    file_.open(path, std::ios::app);
}

void TelemetryLogger::write_line(const std::string& json_str)
{
    std::lock_guard<std::mutex> lock(mutex_);
    ensure_file_open();
    if (file_.is_open()) {
        file_ << json_str << "\n";
        file_.flush();
    }
}

void TelemetryLogger::log_recommendation(const Recommendation& rec)
{
    nlohmann::json j;
    j["ts"]   = format_ts_ms(rec.generated_at_ms);
    j["type"] = "recommendation";

    nlohmann::json data;
    data["symbol"]            = rec.symbol;
    data["action"]            = action_str(rec.action);
    data["confidence"]        = rec.confidence;
    data["ttl_ms"]            = rec.ttl_ms;
    data["regime"]            = regime_str(rec.regime);
    data["session"]           = session_str(rec.session_tag);
    data["rationale"]         = rec.rationale;
    data["invalidation"]      = rec.invalidation;
    data["quality_flags"]     = rec.quality_flags;
    data["pattern_ids"]       = rec.pattern_ids;
    data["context_alignment"] = rec.context_alignment;
    data["tf_trigger"]        = rec.tf_trigger;
    data["setup_kind"]        = setup_kind_str(rec.setup_kind);
    j["data"] = data;

    write_line(j.dump());
}

void TelemetryLogger::log_strategy_signal(const StrategySignal& sig)
{
    nlohmann::json j;
    j["ts"]   = format_ts_ms(sig.generated_at_ms);
    j["type"] = "strategy_signal";

    nlohmann::json data;
    data["strategy_id"]         = sig.strategy_id;
    data["action"]              = action_str(sig.action);
    data["confidence"]          = sig.confidence;
    data["setup_kind"]          = setup_kind_str(sig.setup_kind);
    data["tf_trigger"]          = sig.tf_trigger;
    data["rationale"]           = sig.rationale;
    data["contributing_events"] = sig.contributing_events;
    j["data"] = data;

    write_line(j.dump());
}
