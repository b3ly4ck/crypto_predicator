#pragma once

// Интерфейс слоя приёма рыночных данных.
// Реализует: docs/contracts/THREADING_MODEL.md (поток данных)
//
// Реальная реализация (BinanceIngestion через Boost.Beast) добавляется
// при наличии Boost. MockIngestion используется в тестах.

#include "domain/Types.h"

#include <functional>

class IIngestion {
public:
    // Callback вызывается из event loop при получении закрытой свечи
    using CandleCallback = std::function<void(const Candle&)>;

    virtual ~IIngestion() = default;

    virtual void set_candle_callback(CandleCallback cb) = 0;

    // Запустить соединение / начать подачу данных
    virtual void start() = 0;

    // Остановить и закрыть соединение
    virtual void stop() = 0;
};
