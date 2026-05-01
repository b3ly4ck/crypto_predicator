// Реализует: Rules R1-R3, R10, R26; Glossary: BOS, HH/HL/LL/LH
//
// Алгоритм структурных меток:
//   Swing High:
//     bos_price = close_price (strict) | price/high (loose)
//     first seen  → last_hh = price (baseline, нет события)
//     bos_price > last_hh → HH → BOS_Up emitted, last_hh = price
//     bos_price ≤ last_hh → LH → last_lh = price
//
//   Swing Low:
//     bos_price = close_price (strict) | price/low (loose)
//     first seen  → last_ll = price (baseline, нет события)
//     bos_price < last_ll → LL → BOS_Down emitted, last_ll = price
//     bos_price ≥ last_ll → HL → last_hl = price
//
// BOS_Down эмитируется только после как минимум двух swing low,
// BOS_Up — только после как минимум двух swing high.

#include "StructureEngine.h"

#include <cassert>

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

StructureEngine::StructureEngine(const Config& config) : cfg_(config) {}

BosMode StructureEngine::bos_mode_for_tf(const std::string& tf) const
{
    for (const auto& te : cfg_.timeframes) {
        if (te.tf != tf) continue;
        const auto it = cfg_.bos_mode_by_role.find(te.role);
        if (it != cfg_.bos_mode_by_role.end())
            return (it->second == "loose") ? BosMode::Loose : BosMode::Strict;
        break;
    }
    return BosMode::Strict;  // default
}

void StructureEngine::check_invariant(const TfState& st)
{
    // INVARIANT: last_hh > last_hl если bullish_structure == true
    if (st.bullish_structure) {
        assert(st.last_hh.has_value() && st.last_hl.has_value());
        assert(st.last_hh.value() > st.last_hl.value());
    }
    // INVARIANT: last_ll < last_lh если bearish_structure == true
    if (st.bearish_structure) {
        assert(st.last_ll.has_value() && st.last_lh.has_value());
        assert(st.last_ll.value() < st.last_lh.value());
    }
}

// -----------------------------------------------------------------------------
// on_swing
// -----------------------------------------------------------------------------

std::vector<BosDetected> StructureEngine::on_swing(const SwingPoint& swing,
                                                    const std::string& tf)
{
    // Rule R27: provisional swings не обновляют структуру
    if (swing.provisional) return {};

    auto& st         = states_[tf];
    const BosMode mode = bos_mode_for_tf(tf);
    std::vector<BosDetected> events;

    if (swing.is_high) {
        // Strict: close центральной свечи должен пробить уровень (Rule R10)
        // Loose:  high (= swing.price) достаточно для wick-breach
        const double bos_price =
            (mode == BosMode::Strict) ? swing.close_price : swing.price;

        if (!st.last_hh.has_value()) {
            // Первый swing high — устанавливаем baseline, событие не эмитируем
            st.last_hh = swing.price;
        } else if (bos_price > st.last_hh.value()) {
            // HH сформирован → BOS_Up (R1, R3)
            BosDetected ev;
            ev.type         = StructureEventType::BOS_Up;
            ev.broken_level = st.last_hh.value();
            ev.mode         = mode;
            // Rule R26: loose-BOS → confirmed = false
            ev.confirmed    = (mode == BosMode::Strict);
            ev.timeframe    = tf;
            ev.time_ms      = swing.time_ms;
            events.push_back(ev);

            st.last_hh = swing.price;

            // Обновляем bullish_structure при наличии последнего HL
            if (st.last_hl.has_value() && st.last_hh.value() > st.last_hl.value())
                st.bullish_structure = true;
        } else {
            // LH сформирован (медвежий знак, R2)
            st.last_lh = swing.price;
            // bearish_structure требует также последнего LL
            if (st.last_ll.has_value() && st.last_ll.value() < swing.price)
                st.bearish_structure = true;
        }
    } else {
        // Swing Low
        const double bos_price =
            (mode == BosMode::Strict) ? swing.close_price : swing.price;

        if (!st.last_ll.has_value()) {
            // Первый swing low — baseline
            st.last_ll = swing.price;
        } else if (bos_price < st.last_ll.value()) {
            // LL сформирован → BOS_Down (R2, R3)
            BosDetected ev;
            ev.type         = StructureEventType::BOS_Down;
            ev.broken_level = st.last_ll.value();
            ev.mode         = mode;
            ev.confirmed    = (mode == BosMode::Strict);
            ev.timeframe    = tf;
            ev.time_ms      = swing.time_ms;
            events.push_back(ev);

            st.last_ll = swing.price;

            if (st.last_lh.has_value() && st.last_ll.value() < st.last_lh.value())
                st.bearish_structure = true;
        } else {
            // HL сформирован (бычий знак, R1, R3)
            st.last_hl = swing.price;
            if (st.last_hh.has_value() && st.last_hh.value() > swing.price)
                st.bullish_structure = true;
        }
    }

    check_invariant(st);
    return events;
}

// -----------------------------------------------------------------------------
// get_state / reset
// -----------------------------------------------------------------------------

StructureEngine::StructureState StructureEngine::get_state(const std::string& tf) const
{
    const auto it = states_.find(tf);
    if (it == states_.end()) return {};

    const TfState& st = it->second;
    StructureState out;
    out.last_hh          = st.last_hh;
    out.last_hl          = st.last_hl;
    out.last_ll          = st.last_ll;
    out.last_lh          = st.last_lh;
    out.bullish_structure = st.bullish_structure;
    out.bearish_structure = st.bearish_structure;
    return out;
}

void StructureEngine::reset(const std::string& tf)
{
    states_.erase(tf);
}
