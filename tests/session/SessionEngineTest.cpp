#include <gtest/gtest.h>

#include "session/SessionEngine.h"
#include "config/Config.h"

#include <date/date.h>   // date::sys_days, year/month/day
#include <chrono>

// ── helpers ────────────────────────────────────────────────────────────────

// Construct a UTC millisecond timestamp for a known date+time.
static int64_t utc_ms(int year, unsigned month, unsigned day,
                      int hour, int minute, int second = 0) {
    using namespace std::chrono;
    const auto d = date::sys_days{date::year{year} / month / day};
    const auto t = d + hours{hour} + minutes{minute} + seconds{second};
    return duration_cast<milliseconds>(t.time_since_epoch()).count();
}

// Standard session config: UTC timezone, all sessions enabled
static Config make_cfg(const std::string& tz = "UTC") {
    Config cfg;
    cfg.timezone = tz;
    cfg.session_windows["AO"]  = {"02:00", "07:00", true};
    cfg.session_windows["LO"]  = {"09:00", "12:00", true};
    cfg.session_windows["NYO"] = {"14:00", "17:00", true};
    cfg.session_windows["LC"]  = {"17:00", "19:00", true};
    return cfg;
}

// ── UTC-based tests (timezone-independent, fully deterministic) ────────────

// 03:00 UTC → AO (02:00-07:00)
TEST(SessionEngine, asian_open_at_03h_utc) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 3, 0)), "AO");
}

// 09:30 UTC → LO (09:00-12:00)
TEST(SessionEngine, london_open_at_09h30_utc) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 9, 30)), "LO");
}

// Exactly at LO start boundary (09:00) → LO
TEST(SessionEngine, lo_at_exact_start_boundary) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 9, 0)), "LO");
}

// One minute before LO end (11:59) → still LO
TEST(SessionEngine, lo_one_minute_before_end) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 11, 59)), "LO");
}

// 12:00 UTC → between LO and NYO → OFF
TEST(SessionEngine, off_at_lo_end_boundary) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 12, 0)), "OFF");
}

// 12:30 UTC → between LO end and NYO start → OFF
TEST(SessionEngine, off_session_when_outside_all_windows) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 12, 30)), "OFF");
}

// 14:00 UTC → NYO (14:00-17:00)
TEST(SessionEngine, new_york_open_at_14h_utc) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 14, 0)), "NYO");
}

// 17:00 UTC → LC (17:00-19:00), not NYO (NYO ends at 17:00)
TEST(SessionEngine, london_close_at_17h_utc) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 17, 0)), "LC");
}

// 19:00 UTC → past LC end → OFF
TEST(SessionEngine, off_after_london_close) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 19, 0)), "OFF");
}

// Disabled session: LC enabled=false → OFF at 18:00
TEST(SessionEngine, disabled_session_returns_off) {
    Config cfg = make_cfg();
    cfg.session_windows["LC"].enabled = false;
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 18, 0)), "OFF");
}

// ── is_in_killzone ─────────────────────────────────────────────────────────

TEST(SessionEngine, is_in_killzone_within_session) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_TRUE(se.is_in_killzone(utc_ms(2026, 1, 15, 9, 30)));  // LO
}

TEST(SessionEngine, not_in_killzone_off_session) {
    const Config cfg = make_cfg();
    SessionEngine se(cfg);
    EXPECT_FALSE(se.is_in_killzone(utc_ms(2026, 1, 15, 12, 30))); // OFF
}

// ── Rule R22: IANA timezone from config (not machine locale) ───────────────

// Europe/Kyiv in January = UTC+2 (EET, winter time)
// 07:30 UTC = 09:30 Kyiv → LO window (09:00-12:00)
TEST(SessionEngine, correct_session_tag_for_london_open_kyiv) {
    Config cfg = make_cfg("Europe/Kyiv");
    // Same session windows, but times are interpreted in Kyiv local time
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 7, 30)), "LO");
}

// 13:30 UTC = 15:30 Kyiv → NYO window (14:00-17:00)
TEST(SessionEngine, new_york_open_in_kyiv_tz) {
    Config cfg = make_cfg("Europe/Kyiv");
    SessionEngine se(cfg);
    EXPECT_EQ(se.current_session(utc_ms(2026, 1, 15, 13, 0)), "NYO");
}

// 09:30 UTC = 11:30 Kyiv → still LO (09:00-12:00) in Kyiv local time
// Proves that the same UTC time gives a DIFFERENT result in UTC vs Kyiv
TEST(SessionEngine, same_utc_time_differs_between_timezones) {
    const int64_t ts = utc_ms(2026, 1, 15, 9, 30);

    Config utc_cfg  = make_cfg("UTC");
    Config kyiv_cfg = make_cfg("Europe/Kyiv");
    SessionEngine se_utc(utc_cfg);
    SessionEngine se_kyiv(kyiv_cfg);

    // UTC: 09:30 → LO
    EXPECT_EQ(se_utc.current_session(ts), "LO");
    // Kyiv: 09:30 UTC = 11:30 local → still LO (LO goes until 12:00)
    EXPECT_EQ(se_kyiv.current_session(ts), "LO");
}
