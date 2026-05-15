#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

enum class Regime {
    TrendUp,
    TrendDown,
    Range,
    HighVol,
    LowLiq,
    WyckoffAccumulation,   // грубый контекст (Rule R16)
    WyckoffDistribution,   // грубый контекст (Rule R16)
    Warmup,                // недостаточно данных (Rule R27)
    Unknown
};

enum class Action {
    Long,
    Short,
    Flat
};

enum class StructureEventType {
    SwingHighFormed,
    SwingLowFormed,
    BOS_Up,        // strict: close beyond level
    BOS_Down,
    mBOS_Up,       // minor: internal structure
    mBOS_Down,
    CHOCH_Up,      // change of character
    CHOCH_Down,
    HH,            // confirmed structural labels
    HL,
    LL,
    LH
};

enum class LiquidityType {
    BSL,   // buy stops above high
    SSL,   // sell stops below low
    EQH,   // equal highs
    EQL,   // equal lows
    PDH,   // previous day high
    PDL,   // previous day low
    PWH,   // previous week high
    PWL,   // previous week low
    PMH,   // previous month high
    PML    // previous month low
};

enum class ZoneType {
    OrderBlock_Bull,
    OrderBlock_Bear,
    BreakerBlock_Bull,
    BreakerBlock_Bear,
    MitigationBlock_Bull,
    MitigationBlock_Bear,
    FVG_Bull,
    FVG_Bear,
    WickZone_Bull,
    WickZone_Bear
};

enum class SetupKind {
    OB,      // TTL: до закрытия текущей свечи рабочего TF + ob_extra_bars
    FVG,     // TTL: fvg_ttl_min минут (фиксированный)
    BOS,     // TTL: событийный — до следующего BOS/CHOCH против сценария
    Sweep,   // TTL: sweep_ttl_min минут
    PO3,     // TTL: po3_ttl_min минут
    Range,   // TTL: range_ttl_min минут
    Unknown  // safe fallback: 15 минут
};

enum class BosMode {
    Strict,  // close beyond level (Rule R10)
    Loose    // wick breach (Rule R10)
};

enum class LoEMode {
    Bars,    // сравнение количества баров (legacy, Rule R6)
    Energy   // сравнение bars * avg_range (Rule R25, для entry TF)
};

enum class SessionTag {
    AsianOpen,     // AO: 02:00–07:00
    LondonOpen,    // LO: 09:00–12:00
    NewYorkOpen,   // NYO: 14:00–17:00
    LondonClose,   // LC: 17:00–19:00
    OffSession     // вне всех KZ
};

enum class HtfBias {
    Bullish,
    Bearish,
    Neutral
};

struct Candle {
    int64_t     open_time_ms;
    int64_t     close_time_ms;
    double      open;
    double      high;
    double      low;
    double      close;
    double      volume;
    std::string symbol;
    std::string timeframe;    // "4H", "1H", "15m", "5m"
    bool        is_synthetic; // true = synthetic fill при gap (GAP_HANDLING)
};

struct SwingPoint {
    int64_t     time_ms;
    double      price;        // high для swing high, low для swing low
    double      close_price;  // close центральной свечи (для BOS strict mode, Rule R10)
    bool        is_high;      // true = swing high, false = swing low
    int         mode;         // 3 или 5 (bar window, Rule B.4)
    std::string timeframe;
    bool        provisional;  // true = сформирован в период warmup (Rule R27)
};

struct LiquidityLevel {
    LiquidityType type;
    double        price;
    int64_t       formed_time_ms;
    bool          swept;
    double        sweep_depth_atr;   // глубина прокола в единицах ATR (Rule R11)
    std::string   timeframe;
};

struct Zone {
    ZoneType    type;
    double      price_top;
    double      price_bottom;
    double      price_mid;           // (price_top + price_bottom) / 2
    int64_t     formed_time_ms;
    int64_t     last_touch_ms;
    int         touch_count;
    bool        fresh;               // true = не был протестирован
    double      fill_pct;            // для FVG: 0.0 / 0.5 / 1.0; иначе 0.0
    std::string timeframe;
    SetupKind   setup_kind;          // соответствующий setup для TTL selection (Rule R24)
};

struct FeatureSnapshot {
    // --- Volatility ---
    double atr_14;              // ATR(14) на рабочем TF
    double vol_ratio;           // текущий vol / средний vol (N-барное окно)

    // --- Spread / Liquidity proxy ---
    double spread_proxy;        // (high - low) / close

    // --- Momentum ---
    int    impulse_bars;        // количество баров последнего импульса
    int    correction_bars;     // количество баров текущей коррекции
    double impulse_energy;      // impulse_bars * avg_range_per_bar (Rule R25)
    double correction_energy;   // correction_bars * avg_range_per_bar (Rule R25)

    // --- Premium / Discount ---
    double eq_position;         // 0.0 = range low, 1.0 = range high, 0.5 = EQ
    bool   in_discount;         // eq_position < 0.5
    bool   in_premium;          // eq_position > 0.5
    bool   in_ote;              // eq_position in [ote_range.low, ote_range.high] (Rule R5)

    // --- LoE gate (Rule R6, R25) ---
    bool   loe_pass;            // true = условие LoE выполнено (bars или energy mode)

    // --- RSI ---
    double rsi_14;
    bool   rsi_hidden_div_bull;
    bool   rsi_hidden_div_bear;
    bool   rsi_classic_div_bull;
    bool   rsi_classic_div_bear;

    // --- Session ---
    SessionTag  session_tag;
    bool        in_killzone;

    // --- Data freshness ---
    int64_t computed_at_ms;
    int64_t data_staleness_ms;  // ms с момента последней live-свечи (для QualityGates)

    // --- Warmup (Rule R27) ---
    bool    is_warmed_up;       // true если store.is_ready() на момент вычисления

    // --- HTF Bias (Rules R1-R5) ---
    HtfBias htf_bias = HtfBias::Neutral;

    // --- Price action (entry TF; модификаторы стратегий) ---
    bool bullish_pin_bar          = false;
    bool bearish_pin_bar          = false;
    bool bullish_rejection        = false;
    bool bearish_rejection        = false;
    bool inside_breakout_bull     = false;
    bool inside_breakout_bear     = false;
    bool three_bar_reversal_bull  = false;
    bool three_bar_reversal_bear  = false;
    bool pa_confirmed_bull        = false;
    bool pa_confirmed_bear        = false;

    // --- Контекст: объём / VWAP / squeeze ---
    bool   volume_spike    = false;
    bool   vwap_valid      = false;
    double rolling_vwap    = 0.0;
    bool   above_vwap      = false;
    bool   below_vwap      = false;
    bool   squeeze         = false;
    bool   squeeze_fired   = false;
};

struct StrategySignal {
    std::string              strategy_id;
    Action                   action;
    double                   confidence;           // 0.0 – 1.0
    SetupKind                setup_kind;           // для выбора TTL (Rule R24)
    std::string              tf_trigger;           // TF на котором возник сигнал ("5m", "15m", ...)
    std::string              rationale;
    std::vector<std::string> contributing_events;  // ID событий (BOS, sweep, zone touch)
    int64_t                  generated_at_ms;

    std::optional<double> stop_loss;
    std::optional<double> take_profit_1;
    std::optional<double> take_profit_2;
};

struct Recommendation {
    Action                   action;
    double                   confidence;           // 0.0 – 1.0
    int64_t                  ttl_ms;              // абсолютный timestamp истечения; 0 = нет TTL (warmup)
    std::string              invalidation;         // текстовое условие отмены сценария
    std::string              rationale;
    SessionTag               session_tag;
    std::vector<std::string> pattern_ids;          // идентификаторы сетапов (из SetupKind + tf)
    std::string              context_alignment;    // "aligned" / "counter" / "neutral"
    std::vector<std::string> quality_flags;        // "warmup" / "plan_incomplete" / "low_liq" / ...
    int64_t                  generated_at_ms;
    std::string              symbol;
    std::string              tf_trigger;           // TF на котором возник сигнал
    Regime                   regime;               // текущий режим рынка
    /// Победивший сетап после aggregate (для Quality Gates: Rule R5 / FVG rebalance).
    SetupKind setup_kind = SetupKind::Unknown;

    std::optional<double> stop_loss;
    std::optional<double> take_profit_1;
    std::optional<double> take_profit_2;
};

struct MarketContext {
    std::string                     symbol;
    std::string                     tf_trigger;
    FeatureSnapshot                 features;
    Regime                          regime;
    double                          regime_confidence;
    std::vector<Zone>               active_zones;         // из ZoneRegistry
    std::vector<LiquidityLevel>     liquidity_pools;      // из LiquidityMap
    std::optional<SwingPoint>       last_swing_high;
    std::optional<SwingPoint>       last_swing_low;
    std::vector<StructureEventType> recent_structure;     // последние N событий структуры
    int64_t                         timestamp_ms;
};

struct SwingPointDetected {
    SwingPoint point;
};

struct LiquiditySweepDetected {
    LiquidityLevel level;
    double         sweep_depth_atr;
    bool           closed_back;   // цена вернулась в диапазон до закрытия бара
    std::string    timeframe;
};

struct BosDetected {
    StructureEventType type;
    double             broken_level;
    BosMode            mode;       // strict или loose (Rule R10)
    bool               confirmed;  // loose → false до strict подтверждения (Rule R26)
    std::string        timeframe;
    int64_t            time_ms;
};

struct FvgDetected {
    Zone   zone;
    double fill_pct;   // 0.0 при обнаружении
};

struct ZoneTouchDetected {
    Zone    zone;
    double  touch_price;
    double  fill_pct;   // текущий % заполнения зоны (Rule R23 fvg_weights)
    int64_t time_ms;
};

using MarketStructureEvent = std::variant<
    SwingPointDetected,
    LiquiditySweepDetected,
    BosDetected,
    FvgDetected,
    ZoneTouchDetected>;
