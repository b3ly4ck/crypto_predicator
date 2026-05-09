// Реализует: PHASE2_DEV.md задача 2.2
// Правила: R1-R3, R10, R26

#include "detection/StructureEngine.h"

#include <gtest/gtest.h>

// -----------------------------------------------------------------------------
// Вспомогательные функции
// -----------------------------------------------------------------------------

static Config make_test_config(const std::string& entry_bos_mode = "strict")
{
    Config cfg;
    cfg.symbols              = {"BTCUSDT"};
    cfg.max_symbols          = 3;
    cfg.warmup_bars_required = 50;
    cfg.swing_window         = 5;
    cfg.timeframes           = {
        {"4H",  "context"},
        {"1H",  "direction"},
        {"15m", "trigger"},
        {"5m",  "entry"}
    };
    cfg.bos_mode_by_role = {
        {"context",   "strict"},
        {"direction", "strict"},
        {"trigger",   "strict"},
        {"entry",     entry_bos_mode}
    };
    return cfg;
}

// Создать SwingPoint с явным close_price (для strict/loose тестов)
static SwingPoint make_swing(bool is_high,
                             double price,
                             double close_price,
                             const std::string& tf = "5m",
                             int64_t time_ms = 1'000'000LL,
                             bool provisional = false)
{
    SwingPoint sp{};
    sp.time_ms    = time_ms;
    sp.price      = price;
    sp.close_price = close_price;
    sp.is_high    = is_high;
    sp.mode       = 5;
    sp.timeframe  = tf;
    sp.provisional = provisional;
    return sp;
}

// Swing где close == price (clean: нет wick за пределы close)
static SwingPoint make_clean_swing(bool is_high,
                                   double price,
                                   const std::string& tf = "5m",
                                   int64_t time_ms = 1'000'000LL)
{
    return make_swing(is_high, price, price, tf, time_ms);
}

// -----------------------------------------------------------------------------
// Тест 1: BOS_Up эмитируется при формировании HH
//
// Последовательность: first_LL → first_HH → HL → HH → BOS_Up
// Ожидание: on_swing при формировании HH возвращает BosDetected{BOS_Up}.
// -----------------------------------------------------------------------------

TEST(StructureEngine, emits_bos_on_hh_break)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // 1. Первый swing low (baseline LL, нет события)
    auto ev1 = eng.on_swing(make_clean_swing(false, 95.0, "5m", 100), "5m");
    EXPECT_TRUE(ev1.empty());

    // 2. Первый swing high (baseline HH, нет события)
    auto ev2 = eng.on_swing(make_clean_swing(true, 100.0, "5m", 200), "5m");
    EXPECT_TRUE(ev2.empty());

    // 3. Swing low выше baseline (HL — бычий признак)
    auto ev3 = eng.on_swing(make_clean_swing(false, 97.0, "5m", 300), "5m");
    EXPECT_TRUE(ev3.empty());

    // 4. Swing high выше baseline HH=100 → HH → BOS_Up
    const auto ev4 = eng.on_swing(make_clean_swing(true, 105.0, "5m", 400), "5m");
    ASSERT_EQ(ev4.size(), 1u);
    EXPECT_EQ(ev4[0].type,          StructureEventType::BOS_Up);
    EXPECT_DOUBLE_EQ(ev4[0].broken_level, 100.0);
    EXPECT_EQ(ev4[0].mode,          BosMode::Strict);
    EXPECT_TRUE(ev4[0].confirmed);  // strict → confirmed

    // Bullish structure активна
    const auto state = eng.get_state("5m");
    EXPECT_TRUE(state.bullish_structure);
    EXPECT_DOUBLE_EQ(state.last_hh.value(), 105.0);
}

// -----------------------------------------------------------------------------
// Тест 2: strict mode — wick пробивает уровень, но close ниже → нет BOS
//
// Rule R10: strict = close must be beyond level.
// Ожидание: BOS не эмитируется, формируется LH.
// -----------------------------------------------------------------------------

TEST(StructureEngine, strict_bos_requires_close)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Baseline HH = 100.0
    eng.on_swing(make_clean_swing(true, 100.0, "5m", 100), "5m");

    // Wick до 102, close только 98.5 (ниже 100) — в strict режиме: не BOS
    const auto events = eng.on_swing(
        make_swing(true, /*price/high=*/102.0, /*close=*/98.5, "5m", 200), "5m");

    EXPECT_TRUE(events.empty()) << "Strict mode must NOT emit BOS when close < level";

    // Вместо BOS → LH сформирован
    const auto state = eng.get_state("5m");
    EXPECT_TRUE(state.last_lh.has_value());
    EXPECT_DOUBLE_EQ(state.last_lh.value(), 102.0);
}

// -----------------------------------------------------------------------------
// Тест 3: loose mode — wick пробивает уровень → BOS (Rule R10)
//
// Те же входные данные, что в тесте 2, но режим = loose.
// Ожидание: BOS_Up эмитируется, confirmed = false.
// -----------------------------------------------------------------------------

TEST(StructureEngine, loose_bos_accepts_wick)
{
    Config cfg = make_test_config("loose");
    StructureEngine eng(cfg);

    // Baseline HH = 100.0
    eng.on_swing(make_clean_swing(true, 100.0, "5m", 100), "5m");

    // Wick до 102, close только 98.5 — в loose режиме wick достаточен
    const auto events = eng.on_swing(
        make_swing(true, /*price/high=*/102.0, /*close=*/98.5, "5m", 200), "5m");

    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].type, StructureEventType::BOS_Up);
    EXPECT_EQ(events[0].mode, BosMode::Loose);
    // Rule R26: loose-BOS → confirmed = false
    EXPECT_FALSE(events[0].confirmed);
}

// -----------------------------------------------------------------------------
// Тест 4: reset() очищает всё состояние TF
//
// Ожидание: get_state возвращает пустые optional, оба флага = false.
// -----------------------------------------------------------------------------

TEST(StructureEngine, reset_clears_state)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Накапливаем состояние
    eng.on_swing(make_clean_swing(false, 95.0, "5m", 100), "5m");
    eng.on_swing(make_clean_swing(true,  100.0, "5m", 200), "5m");
    eng.on_swing(make_clean_swing(false, 97.0, "5m", 300), "5m");

    // Убеждаемся, что что-то накопилось
    const auto before = eng.get_state("5m");
    EXPECT_TRUE(before.last_hh.has_value());

    eng.reset("5m");

    const auto after = eng.get_state("5m");
    EXPECT_FALSE(after.last_hh.has_value());
    EXPECT_FALSE(after.last_hl.has_value());
    EXPECT_FALSE(after.last_ll.has_value());
    EXPECT_FALSE(after.last_lh.has_value());
    EXPECT_FALSE(after.bullish_structure);
    EXPECT_FALSE(after.bearish_structure);
}

// -----------------------------------------------------------------------------
// Тест 5: Rule R26 — loose-BOS: confirmed = false (downgrade)
//
// Проверяем, что BosDetected.confirmed = false для всех loose-BOS событий.
// Confidence *= 0.7 применяет Strategy/Policy — не StructureEngine.
// -----------------------------------------------------------------------------

TEST(StructureEngine, rule_r26_loose_downgrade)
{
    Config cfg = make_test_config("loose");
    StructureEngine eng(cfg);

    // Baseline HH = 100.0
    eng.on_swing(make_clean_swing(true, 100.0, "5m", 100), "5m");

    // Loose-BOS: wick=103, close=99 (< 100)
    const auto events = eng.on_swing(
        make_swing(true, 103.0, 99.0, "5m", 200), "5m");

    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].mode, BosMode::Loose);
    // Rule R26: BosDetected.confirmed = false при loose-BOS
    EXPECT_FALSE(events[0].confirmed)
        << "Rule R26: loose-BOS must have confirmed=false";
}

// -----------------------------------------------------------------------------
// Тест 6: BOS_Down эмитируется при формировании LL (R2, R3)
// -----------------------------------------------------------------------------

TEST(StructureEngine, emits_bos_on_ll_break)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Baseline LL = 100
    eng.on_swing(make_clean_swing(false, 100.0, "5m", 100), "5m");
    // Baseline HH = 105
    eng.on_swing(make_clean_swing(true, 105.0, "5m", 200), "5m");
    // LH (нет события, медвежий признак)
    eng.on_swing(make_clean_swing(true, 103.0, "5m", 300), "5m");
    // LL — BOS_Down
    const auto events = eng.on_swing(make_clean_swing(false, 97.0, "5m", 400), "5m");

    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].type, StructureEventType::BOS_Down);
    EXPECT_DOUBLE_EQ(events[0].broken_level, 100.0);
    EXPECT_TRUE(events[0].confirmed);  // strict
}

// -----------------------------------------------------------------------------
// Тест 7: provisional swings не обновляют структуру (Rule R27)
// -----------------------------------------------------------------------------

TEST(StructureEngine, provisional_swings_ignored)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Baseline HH = 100, из provisional swing
    SwingPoint prov = make_clean_swing(true, 100.0, "5m", 100);
    prov.provisional = true;
    const auto ev = eng.on_swing(prov, "5m");

    EXPECT_TRUE(ev.empty());

    // Состояние не должно было измениться
    const auto state = eng.get_state("5m");
    EXPECT_FALSE(state.last_hh.has_value())
        << "Provisional swing must not update structure (Rule R27)";
}

// -----------------------------------------------------------------------------
// Тест 8: get_state возвращает корректную StructureState
// -----------------------------------------------------------------------------

TEST(StructureEngine, get_state_tracks_labels)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    eng.on_swing(make_clean_swing(false, 95.0, "5m", 100), "5m");   // LL baseline
    eng.on_swing(make_clean_swing(true,  100.0, "5m", 200), "5m");  // HH baseline
    eng.on_swing(make_clean_swing(false, 97.0, "5m", 300), "5m");   // HL

    const auto state = eng.get_state("5m");
    EXPECT_DOUBLE_EQ(state.last_hh.value(), 100.0);
    EXPECT_DOUBLE_EQ(state.last_hl.value(), 97.0);
    EXPECT_DOUBLE_EQ(state.last_ll.value(), 95.0);
    EXPECT_TRUE(state.bullish_structure);
}

// -----------------------------------------------------------------------------
// Тест 9: bullish_structure сбрасывается, если отношение HH > HL перестало быть истинным
//
// Регрессия под replay: ранее флаг мог оставаться "липким" и нарушать assert-инвариант.
// -----------------------------------------------------------------------------

TEST(StructureEngine, bullish_flag_recomputed_when_hl_moves_above_hh)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Сформировать baseline и бычью структуру:
    // LL=95, HH=100, HL=97 => bullish=true (100 > 97)
    eng.on_swing(make_clean_swing(false, 95.0, "5m", 100), "5m");
    eng.on_swing(make_clean_swing(true,  100.0, "5m", 200), "5m");
    eng.on_swing(make_clean_swing(false, 97.0, "5m", 300), "5m");

    auto state = eng.get_state("5m");
    ASSERT_TRUE(state.bullish_structure);
    ASSERT_TRUE(state.last_hh.has_value());
    ASSERT_TRUE(state.last_hl.has_value());
    EXPECT_GT(state.last_hh.value(), state.last_hl.value());

    // Обновляем HL выше HH (без пробоя LL) => HH > HL становится ложным.
    // После пересчёта флаг bullish_structure обязан сброситься.
    eng.on_swing(make_clean_swing(false, 101.0, "5m", 400), "5m");

    state = eng.get_state("5m");
    ASSERT_TRUE(state.last_hh.has_value());
    ASSERT_TRUE(state.last_hl.has_value());
    EXPECT_LE(state.last_hh.value(), state.last_hl.value());
    EXPECT_FALSE(state.bullish_structure);
}

// -----------------------------------------------------------------------------
// Тест 10: bearish_structure сбрасывается, если отношение LL < LH перестало быть истинным
// -----------------------------------------------------------------------------

TEST(StructureEngine, bearish_flag_recomputed_when_lh_moves_below_ll)
{
    Config cfg = make_test_config("strict");
    StructureEngine eng(cfg);

    // Baseline LL=100, baseline HH=105
    eng.on_swing(make_clean_swing(false, 100.0, "5m", 100), "5m");
    eng.on_swing(make_clean_swing(true,  105.0, "5m", 200), "5m");

    // LH=103 => bearish=true (100 < 103)
    eng.on_swing(make_clean_swing(true, 103.0, "5m", 300), "5m");
    auto state = eng.get_state("5m");
    ASSERT_TRUE(state.bearish_structure);
    ASSERT_TRUE(state.last_ll.has_value());
    ASSERT_TRUE(state.last_lh.has_value());
    EXPECT_LT(state.last_ll.value(), state.last_lh.value());

    // Новый LH=95 (ниже LL) => LL < LH становится ложным, bearish должен сброситься.
    eng.on_swing(make_clean_swing(true, 95.0, "5m", 400), "5m");

    state = eng.get_state("5m");
    ASSERT_TRUE(state.last_ll.has_value());
    ASSERT_TRUE(state.last_lh.has_value());
    EXPECT_GE(state.last_ll.value(), state.last_lh.value());
    EXPECT_FALSE(state.bearish_structure);
}
