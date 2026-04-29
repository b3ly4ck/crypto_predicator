#pragma once

// Запись Recommendation и StrategySignal в JSONL.
// Формат строки: {"ts":"YYYY-MM-DDTHH:MM:SSZ","type":"...","data":{...}}
// Авто-ротация: artifacts/sessions/YYYY-MM-DD.jsonl
// Thread-safe: внутренний mutex.

#include "domain/Types.h"

#include <fstream>
#include <mutex>
#include <string>

class TelemetryLogger {
public:
    explicit TelemetryLogger(std::string dir);
    ~TelemetryLogger();

    void log_recommendation(const Recommendation& rec);
    void log_strategy_signal(const StrategySignal& sig);

    // Публичный для тестов: текущая дата в формате YYYY-MM-DD (UTC)
    static std::string current_date_str();

private:
    std::string   dir_;
    std::mutex    mutex_;
    std::string   current_date_;
    std::ofstream file_;

    // Убедиться, что файл открыт и соответствует текущей дате (авто-ротация)
    void ensure_file_open();

    // Записать строку в файл (вызывается с захваченным mutex)
    void write_line(const std::string& json_str);

    std::string make_path(const std::string& date_str) const;
};
