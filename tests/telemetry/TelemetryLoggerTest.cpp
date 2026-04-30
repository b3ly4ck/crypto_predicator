#include "telemetry/TelemetryLogger.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>

// -----------------------------------------------------------------------------
// Вспомогательные функции
// -----------------------------------------------------------------------------

static Recommendation make_recommendation(int idx = 0)
{
    Recommendation rec{};
    rec.action            = Action::Flat;
    rec.confidence        = 0.5;
    rec.ttl_ms            = 0;
    rec.invalidation      = "test";
    rec.rationale         = "unit test " + std::to_string(idx);
    rec.session_tag       = SessionTag::OffSession;
    rec.context_alignment = "neutral";
    rec.symbol            = "BTCUSDT";
    rec.tf_trigger        = "5m";
    rec.regime            = Regime::Warmup;
    rec.generated_at_ms   = static_cast<int64_t>(idx) * 60'000LL;
    return rec;
}

// Посчитать количество непустых строк в файле и проверить, что каждая — валидный JSON
static int count_valid_jsonl_lines(const std::string& path)
{
    std::ifstream f(path);
    if (!f.is_open()) return -1;
    int count = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        // Бросит исключение если строка не является корректным JSON
        const auto j = nlohmann::json::parse(line);
        (void)j;
        ++count;
    }
    return count;
}

// Временная директория для тестов: очищается при каждом вызове (идемпотентность)
static std::string make_tmp_dir(const std::string& suffix)
{
    auto dir = std::filesystem::temp_directory_path() / ("recommender_test_" + suffix);
    std::filesystem::remove_all(dir);          // чистим от предыдущих прогонов
    std::filesystem::create_directories(dir);
    return dir.string();
}

// -----------------------------------------------------------------------------
// Тесты
// -----------------------------------------------------------------------------

// 1. Запись 3 рекомендаций → файл содержит 3 валидных JSON-строки
TEST(TelemetryLoggerTest, write_3_recommendations)
{
    const std::string dir = make_tmp_dir("write3");
    TelemetryLogger logger(dir);

    for (int i = 0; i < 3; ++i)
        logger.log_recommendation(make_recommendation(i));

    const std::string date   = TelemetryLogger::current_date_str();
    const std::string path   = dir + "/" + date + ".jsonl";

    EXPECT_EQ(count_valid_jsonl_lines(path), 3);
}

// 2. Повторный запуск (файл уже существует) — дописывает, не перезаписывает
TEST(TelemetryLoggerTest, append_not_overwrite)
{
    const std::string dir  = make_tmp_dir("append");
    const std::string date = TelemetryLogger::current_date_str();
    const std::string path = dir + "/" + date + ".jsonl";

    {
        TelemetryLogger logger1(dir);
        logger1.log_recommendation(make_recommendation(0));
    }
    {
        TelemetryLogger logger2(dir);
        logger2.log_recommendation(make_recommendation(1));
    }

    EXPECT_EQ(count_valid_jsonl_lines(path), 2);
}

// 3. log_strategy_signal тоже пишет корректный JSONL
TEST(TelemetryLoggerTest, write_strategy_signal)
{
    const std::string dir = make_tmp_dir("signal");
    TelemetryLogger logger(dir);

    StrategySignal sig{};
    sig.strategy_id       = "sweep_reversal";
    sig.action            = Action::Long;
    sig.confidence        = 0.75;
    sig.setup_kind        = SetupKind::Sweep;
    sig.tf_trigger        = "5m";
    sig.rationale         = "SSL swept";
    sig.generated_at_ms   = 1'000'000LL;

    logger.log_strategy_signal(sig);

    const std::string path = dir + "/" + TelemetryLogger::current_date_str() + ".jsonl";
    ASSERT_EQ(count_valid_jsonl_lines(path), 1);

    std::ifstream f(path);
    std::string line;
    std::getline(f, line);
    const auto j = nlohmann::json::parse(line);
    EXPECT_EQ(j["type"], "strategy_signal");
    EXPECT_EQ(j["data"]["action"], "LONG");
    EXPECT_EQ(j["data"]["setup_kind"], "Sweep");
}
