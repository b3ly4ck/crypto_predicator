// Реализует: PHASE2_DEV.md задача 2.1
// Правила: SMC_GLOSSARY Swing High/Low, Rule R27

#include "detection/SwingDetector.h"

#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// -----------------------------------------------------------------------------
// Вспомогательные функции
// -----------------------------------------------------------------------------

static Config make_test_config(int swing_window = 5)
{
    Config cfg;
    cfg.symbols              = {"BTCUSDT"};
    cfg.max_symbols          = 3;
    cfg.warmup_bars_required = 50;
    cfg.swing_window         = swing_window;
    cfg.timeframes           = {
        {"4H", "context"},
        {"1H", "direction"},
        {"15m","trigger"},
        {"5m", "entry"}
    };
    return cfg;
}

// Создать 5m-свечу с заданными high/low
static Candle make_candle(int idx, double high, double low = -1.0)
{
    if (low < 0.0) low = high - 2.0;
    constexpr int64_t dur = 300'000LL;  // 5m
    Candle c;
    c.open_time_ms  = static_cast<int64_t>(idx) * dur;
    c.close_time_ms = c.open_time_ms + dur;
    c.open          = (high + low) / 2.0;
    c.high          = high;
    c.low           = low;
    c.close         = c.open;
    c.volume        = 10.0;
    c.symbol        = "BTCUSDT";
    c.timeframe     = "5m";
    c.is_synthetic  = false;
    return c;
}

// Загрузить fixture из JSON-файла
static std::vector<Candle> load_fixture(const std::string& path)
{
    std::ifstream f(path);
    EXPECT_TRUE(f.is_open()) << "Fixture not found: " << path;
    const auto j = nlohmann::json::parse(f);

    std::vector<Candle> out;
    for (const auto& item : j) {
        Candle c;
        c.open_time_ms  = item["open_time_ms"].get<int64_t>();
        c.close_time_ms = item["close_time_ms"].get<int64_t>();
        c.open          = item["open"].get<double>();
        c.high          = item["high"].get<double>();
        c.low           = item["low"].get<double>();
        c.close         = item["close"].get<double>();
        c.volume        = item["volume"].get<double>();
        c.symbol        = item["symbol"].get<std::string>();
        c.timeframe     = item["timeframe"].get<std::string>();
        c.is_synthetic  = item["is_synthetic"].get<bool>();
        out.push_back(c);
    }
    return out;
}

// -----------------------------------------------------------------------------
// Тест 1: 5-bar режим обнаруживает явный пик (свеча 5 из 10)
//
// Fixture: 10 свечей, пик на index=4 (5-я свеча, 1-indexed), high=110.0.
// Ожидание: on_candle при приходе index=6 возвращает SwingPoint{is_high=true, price=110}.
// -----------------------------------------------------------------------------

TEST(SwingDetector, detects_5bar_high)
{
    const std::string fixture_path =
        std::string(TEST_FIXTURES_DIR) + "/candles_btc_5m.json";
    const auto candles = load_fixture(fixture_path);
    ASSERT_EQ(candles.size(), 10u);

    Config cfg = make_test_config(5);
    SwingDetector det(cfg);

    std::optional<SwingPoint> detected_high;
    for (const auto& c : candles) {
        auto result = det.on_candle(c, "5m");
        if (result.has_value() && result->is_high && !detected_high.has_value())
            detected_high = result;
    }

    ASSERT_TRUE(detected_high.has_value()) << "No swing high detected";
    EXPECT_TRUE(detected_high->is_high);
    EXPECT_DOUBLE_EQ(detected_high->price, 110.0);
    // time_ms = open_time_ms свечи index=4 = 4 * 300_000
    EXPECT_EQ(detected_high->time_ms, 4LL * 300'000LL);
    EXPECT_EQ(detected_high->mode, 5);
}

// -----------------------------------------------------------------------------
// Тест 2: flat candles — нет ложных срабатываний
//
// Фикстура: 10 одинаковых свечей (high=100.0, low=98.0).
// Ожидание: on_candle никогда не возвращает SwingPoint.
// Обоснование: условие СТРОГО меньше → равные значения не образуют свинг.
// -----------------------------------------------------------------------------

TEST(SwingDetector, no_false_positive_on_flat)
{
    Config cfg = make_test_config(5);
    SwingDetector det(cfg);

    for (int i = 0; i < 10; ++i) {
        auto result = det.on_candle(make_candle(i, 100.0, 98.0), "5m");
        EXPECT_FALSE(result.has_value())
            << "Unexpected swing detected on flat candles at index " << i;
    }
}

// -----------------------------------------------------------------------------
// Тест 3: 3-bar mode обнаруживает пик быстрее; 5-bar не успевает
//
// Фикстура: 4 свечи [0..3], пик high=110 на index=2.
//   3-bar (half=1): когда приходит candle[3] → window=[1,2,3], center=2 → обнаружен.
//   5-bar (half=2): с 4 свечами буфер никогда не достигает размера 5 → не обнаружен.
// Ожидание: 3-bar возвращает SwingPoint, 5-bar возвращает nullopt для всех 4 свечей.
// -----------------------------------------------------------------------------

TEST(SwingDetector, 3bar_mode_detects_closer)
{
    // highs[2] = 110 — явный пик, остальные < 110
    const std::vector<double> highs = {100.0, 101.0, 110.0, 101.0};

    // 3-bar mode
    {
        Config cfg = make_test_config(3);
        SwingDetector det(cfg);

        std::optional<SwingPoint> detected;
        for (int i = 0; i < 4; ++i) {
            auto r = det.on_candle(make_candle(i, highs[static_cast<size_t>(i)]), "5m");
            if (r.has_value() && r->is_high) detected = r;
        }
        EXPECT_TRUE(detected.has_value())  << "3-bar mode should detect the peak";
        if (detected) EXPECT_DOUBLE_EQ(detected->price, 110.0);
    }

    // 5-bar mode — недостаточно баров справа от пика
    {
        Config cfg = make_test_config(5);
        SwingDetector det(cfg);

        std::optional<SwingPoint> detected;
        for (int i = 0; i < 4; ++i) {
            auto r = det.on_candle(make_candle(i, highs[static_cast<size_t>(i)]), "5m");
            if (r.has_value() && r->is_high) detected = r;
        }
        EXPECT_FALSE(detected.has_value())
            << "5-bar mode should not detect: not enough right bars";
    }
}

// -----------------------------------------------------------------------------
// Тест 4: synthetic candle в окне блокирует детекцию
//
// Если хотя бы одна свеча в окне is_synthetic=true → nullopt (MULTIFRAME_STORE.md).
// -----------------------------------------------------------------------------

TEST(SwingDetector, synthetic_candle_blocks_detection)
{
    Config cfg = make_test_config(5);
    SwingDetector det(cfg);

    // 5 свечей: пик на index=2, но candle[1] synthetic
    const std::vector<double> highs = {100.0, 101.0, 110.0, 101.0, 100.0};
    bool got_swing = false;

    for (int i = 0; i < 5; ++i) {
        Candle c = make_candle(i, highs[static_cast<size_t>(i)]);
        if (i == 1) c.is_synthetic = true;
        auto r = det.on_candle(c, "5m");
        if (r.has_value()) got_swing = true;
    }
    EXPECT_FALSE(got_swing)
        << "Synthetic candle in window must block swing detection";
}

// -----------------------------------------------------------------------------
// Тест 5: get_recent_swings возвращает N последних от старых к новым
// -----------------------------------------------------------------------------

TEST(SwingDetector, get_recent_swings_order)
{
    // Нужно минимум два чётких свинга, разнесённых так, чтобы окна не перекрывались.
    // swing_window=3 → half=1. Пики на index=1 (из [0,1,2]) и index=4 (из [3,4,5]).
    Config cfg = make_test_config(3);
    SwingDetector det(cfg);

    // Свечи 0-5: явные пики на 1 и 4 (при условии строгой монотонности соседей)
    const std::vector<double> highs = {100.0, 110.0, 100.0, 100.0, 115.0, 100.0};
    for (int i = 0; i < 6; ++i)
        det.on_candle(make_candle(i, highs[static_cast<size_t>(i)]), "5m");

    const auto swings = det.get_recent_swings("5m", 10);
    ASSERT_GE(swings.size(), 2u);

    // Старые перед новыми
    EXPECT_LT(swings[0].time_ms, swings[1].time_ms);
    // Оба — swing high
    EXPECT_TRUE(swings[0].is_high);
    EXPECT_TRUE(swings[1].is_high);
    EXPECT_DOUBLE_EQ(swings[0].price, 110.0);
    EXPECT_DOUBLE_EQ(swings[1].price, 115.0);
}

// -----------------------------------------------------------------------------
// Тест 6: provisional=true во время warmup (Rule R27)
// -----------------------------------------------------------------------------

TEST(SwingDetector, rule_r27_provisional_during_warmup)
{
    Config cfg = make_test_config(3);
    cfg.warmup_bars_required = 50;  // нужно 50 свечей
    SwingDetector det(cfg);

    // Только 5 свечей (намного меньше 50) — пик на index=1
    const std::vector<double> highs = {100.0, 110.0, 100.0, 100.0, 115.0};
    std::optional<SwingPoint> first_swing;

    for (int i = 0; i < 5; ++i) {
        auto r = det.on_candle(make_candle(i, highs[static_cast<size_t>(i)]), "5m");
        if (r.has_value() && !first_swing.has_value())
            first_swing = r;
    }

    ASSERT_TRUE(first_swing.has_value());
    EXPECT_TRUE(first_swing->provisional)
        << "Swing during warmup must be marked provisional (Rule R27)";
}
