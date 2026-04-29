#include "store/CandleStore.h"
#include <gtest/gtest.h>

// -----------------------------------------------------------------------------
// Фикстуры
// -----------------------------------------------------------------------------

static Config make_test_config()
{
    Config cfg;
    cfg.symbols              = {"BTCUSDT"};
    cfg.max_symbols          = 3;
    cfg.warmup_bars_required = 50;
    cfg.timeframes = {
        {"4H",  "context"},
        {"1H",  "direction"},
        {"15m", "trigger"},
        {"5m",  "entry"}
    };
    return cfg;
}

static Candle make_candle(const std::string& tf, int idx)
{
    const int64_t dur = CandleStore::tf_duration_ms(tf);
    Candle c;
    c.open_time_ms  = static_cast<int64_t>(idx) * dur;
    c.close_time_ms = c.open_time_ms + dur;
    c.open = c.high = c.low = c.close = 100.0 + idx;
    c.volume        = 1.0;
    c.symbol        = "BTCUSDT";
    c.timeframe     = tf;
    c.is_synthetic  = false;
    return c;
}

// -----------------------------------------------------------------------------
// 1. push 50 свечей 5m → bar_count("5m") == 50
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, push_50_candles_5m)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);

    for (int i = 0; i < 50; ++i)
        store.push(make_candle("5m", i));

    EXPECT_EQ(store.bar_count("5m"), 50u);
}

// -----------------------------------------------------------------------------
// 2. get_recent("5m", 5) возвращает последние 5 в порядке от старых к новым
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, get_recent_returns_oldest_first)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);

    for (int i = 0; i < 10; ++i)
        store.push(make_candle("5m", i));

    const auto recent = store.get_recent("5m", 5);
    ASSERT_EQ(recent.size(), 5u);

    const int64_t dur = CandleStore::tf_duration_ms("5m");
    // Ожидаем свечи 5..9 в хронологическом порядке
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(recent[static_cast<size_t>(i)].open_time_ms,
                  static_cast<int64_t>(5 + i) * dur);
}

// -----------------------------------------------------------------------------
// 3. is_ready() = false пока не накоплено warmup_bars_required для всех TF
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, is_ready_false_before_warmup)
{
    Config cfg = make_test_config();  // warmup_bars_required = 50
    CandleStore store(cfg);

    // Прогреваем только 5m (50 свечей), остальные TF пустые
    for (int i = 0; i < 50; ++i)
        store.push(make_candle("5m", i));

    EXPECT_FALSE(store.is_ready());
    EXPECT_TRUE(store.is_warmed_up("5m"));
    EXPECT_FALSE(store.is_warmed_up("1H"));
}

// -----------------------------------------------------------------------------
// 4. reset_tf("5m"): bar_count("5m") == 0, другие TF не затронуты
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, reset_tf_clears_single_tf)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);

    for (int i = 0; i < 10; ++i)
        store.push(make_candle("5m", i));
    for (int i = 0; i < 5; ++i)
        store.push(make_candle("1H", i));

    store.reset_tf("5m");

    EXPECT_EQ(store.bar_count("5m"), 0u);
    EXPECT_EQ(store.bar_count("1H"), 5u);  // 1H не затронут
}

// -----------------------------------------------------------------------------
// 5. detect_gaps возвращает "5m" при пропуске 11 свечей (MAJOR gap)
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, detect_gaps_detects_major_gap)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);

    // Одна свеча 5m
    store.push(make_candle("5m", 0));
    const int64_t close_ms = CandleStore::tf_duration_ms("5m");  // close_time_ms = 1 * dur

    // Имитируем пропуск 11 свечей
    const int64_t current_time = close_ms + 11LL * CandleStore::tf_duration_ms("5m");
    const auto gaps = store.detect_gaps(current_time);

    ASSERT_EQ(gaps.size(), 1u);
    EXPECT_EQ(gaps.front(), "5m");
}

// -----------------------------------------------------------------------------
// 6. detect_gaps не возвращает TF без данных (пустой буфер — warmup, не gap)
// -----------------------------------------------------------------------------

TEST(CandleStoreTest, detect_gaps_ignores_empty_tf)
{
    Config cfg = make_test_config();
    CandleStore store(cfg);
    // Ни одной свечи не pushed

    const auto gaps = store.detect_gaps(999'999'999LL);
    EXPECT_TRUE(gaps.empty());
}
