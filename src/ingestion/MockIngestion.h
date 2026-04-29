#pragma once

// Заглушка для unit-тестов и воспроизведения сценариев без WebSocket.

#include "IIngestion.h"

class MockIngestion final : public IIngestion {
public:
    void set_candle_callback(CandleCallback cb) override
    {
        callback_ = std::move(cb);
    }

    void start() override {}
    void stop()  override {}

    // Вручную подать свечу как будто она пришла с биржи
    void feed_candle(const Candle& c)
    {
        if (callback_) callback_(c);
    }

private:
    CandleCallback callback_;
};
