# Crypto Predictor

Рекомендательная система на **C++20** для офлайн-анализа исторических свечей криптовалютного фьючерсного рынка.

Проект не подключается к бирже и не исполняет сделки. Программа читает JSON-файл со свечами, прогоняет их через компактный аналитический pipeline и формирует рекомендации `LONG / SHORT / FLAT`. Результат выводится в консоль и сохраняется в JSONL-файл.

---

## Архитектура

```text
JSON replay fixture
        |
        v
ReplayDriver
        |
        v
CandleStore
        |
        +--> SwingDetector
        |        |
        |        v
        |   StructureEngine
        |
        +--> LiquidityMap
        |
        +--> FeatureEngine
        |        |
        |        v
        |   RegimeDetector
        |
        v
SweepReversalStrategy
        |
        v
PolicyAggregator
        |
        v
RecommendationPrinter + artifacts/replay_<timestamp>.jsonl
```

### Этапы обработки

| # | Компонент | Назначение |
|---:|---|---|
| 1 | `ReplayDriver` | Загружает свечи из JSON и по одной передает их в pipeline. |
| 2 | `CandleStore` | Хранит последние свечи по настроенным таймфреймам. |
| 3 | `SwingDetector` | Ищет локальные swing high / swing low. |
| 4 | `StructureEngine` | Отслеживает структурные события рынка: BOS / mBOS. |
| 5 | `LiquidityMap` | Хранит уровни ликвидности и отмечает swept-уровни. |
| 6 | `FeatureEngine` | Считает ATR, объемные признаки, premium/discount и контекстные признаки. |
| 7 | `RegimeDetector` | Классифицирует текущее состояние рынка. |
| 8 | `SweepReversalStrategy` | Генерирует торговый сигнал на основе sweep и структуры. |
| 9 | `PolicyAggregator` | Превращает сигналы в финальную рекомендацию. |

---

## Требования для сборки

Нужны:

- CMake 3.20+
- компилятор с поддержкой C++20
- Windows + MSVC или Linux/macOS + GCC/Clang
- доступ к интернету при первой конфигурации CMake, так как зависимости подтягиваются через `FetchContent`

Зависимости:

| Библиотека | Версия / ref | Для чего используется |
|---|---|---|
| `nlohmann/json` | `v3.11.3` | Чтение replay-свечей и запись JSONL-рекомендаций. |
| `yaml-cpp` | `4861d049534ed6f2c51c45b01d7c2926022e5f3f` | Загрузка `configs/app.example.yaml`. |

---

## Сборка

### Windows PowerShell

```powershell
cmake -S . -B build -DFUTURES_REC_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Исполняемый файл:

```text
build\src\Release\futures_recommender.exe
```

### Linux / macOS

```bash
cmake -S . -B build -DFUTURES_REC_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Исполняемый файл:

```text
build/src/futures_recommender
```

---

## Запуск

Компактная версия поддерживает только replay-режим.

### Windows PowerShell

```powershell
.\build\src\Release\futures_recommender.exe --config .\configs\app.example.yaml --replay .\tests\fixtures\replay_btc_5m_500bars.json
```

### Linux / macOS

```bash
./build/src/futures_recommender --config configs/app.example.yaml --replay tests/fixtures/replay_btc_5m_500bars.json
```

Ожидаемый результат:

```text
[INFO]  Futures Recommender  symbol=BTCUSDT  tfs=[5m(entry)]  warmup=50 bars
[INFO]  Mode: REPLAY  file=tests/fixtures/replay_btc_5m_500bars.json
[ReplayDriver] Writing recommendations to artifacts/replay_<timestamp>.jsonl
[INFO]  Replay complete. Recommendations: 500
```

Файл с результатом создается здесь:

```text
artifacts/replay_<timestamp>.jsonl
```

---

## Конфигурация

Пример конфига находится в `configs/app.example.yaml`.

```yaml
symbols: ["BTCUSDT"]

timeframes:
  - { tf: "5m", role: entry }

warmup_bars:
  entry: 50

swing_window:        5
minor_sweep_atr_mult: 0.2

ttl:
  sweep_ttl_min: 30

ote_range:
  low:  0.62
  high: 0.79

confidence_delta_for_flip: 0.15
entry_trigger_ttl_bars:    3

loe_mode: "energy"

bos_mode_by_role:
  entry: loose

max_vol_ratio:    3.0
min_spread_proxy: 0.0001

pattern_toggles:
  sweep_reversal: true

log_level: "info"
```

Текущий пример запускает replay для одного инструмента `BTCUSDT` на таймфрейме `5m`.

---

## Формат результата

Каждая строка в `artifacts/replay_<timestamp>.jsonl` является отдельным JSON-объектом.

```json
{
  "action": "LONG",
  "confidence": 0.4,
  "ttl_ms": 1800000,
  "rationale": "Sweep reversal setup",
  "invalidation": "Opposite market structure event",
  "pattern_ids": ["Sweep"],
  "quality_flags": [],
  "generated_at_ms": 1715000000000,
  "symbol": "BTCUSDT",
  "tf_trigger": "5m",
  "context_alignment": "aligned",
  "setup_kind": "Sweep"
}
```

| Поле | Описание |
|---|---|
| `action` | Финальная рекомендация: `LONG`, `SHORT` или `FLAT`. |
| `confidence` | Уверенность модели от `0.0` до `1.0`. |
| `ttl_ms` | Время актуальности рекомендации в миллисекундах или `event_driven`. |
| `rationale` | Краткое объяснение рекомендации. |
| `invalidation` | Условие отмены сценария. |
| `pattern_ids` | Идентификаторы найденных паттернов. |
| `quality_flags` | Дополнительные флаги от policy-логики. |
| `generated_at_ms` | Время свечи, на которой сформирована рекомендация. |
| `symbol` | Торговый инструмент. |
| `tf_trigger` | Таймфрейм, на котором сработал сигнал. |
| `context_alignment` | `aligned`, `counter` или `neutral`. |
| `setup_kind` | Тип сетапа. |

---

## Структура проекта

```text
.
├── CMakeLists.txt
├── configs/
│   └── app.example.yaml
├── src/
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── config/
│   │   ├── Config.cpp
│   │   └── Config.h
│   ├── detection/
│   │   ├── PremiumDiscountCalc.cpp
│   │   ├── PremiumDiscountCalc.h
│   │   ├── StructureEngine.cpp
│   │   ├── StructureEngine.h
│   │   ├── SwingDetector.cpp
│   │   └── SwingDetector.h
│   ├── domain/
│   │   ├── Events.h
│   │   └── Types.h
│   ├── features/
│   │   ├── ATRCalculator.cpp
│   │   ├── ATRCalculator.h
│   │   ├── FeatureEngine.cpp
│   │   └── FeatureEngine.h
│   ├── output/
│   │   └── RecommendationPrinter.h
│   ├── policy/
│   │   ├── PolicyAggregator.cpp
│   │   └── PolicyAggregator.h
│   ├── regime/
│   │   ├── RegimeDetector.cpp
│   │   └── RegimeDetector.h
│   ├── replay/
│   │   ├── ReplayDriver.cpp
│   │   └── ReplayDriver.h
│   ├── store/
│   │   ├── CandleStore.cpp
│   │   ├── CandleStore.h
│   │   ├── LiquidityMap.cpp
│   │   └── LiquidityMap.h
│   └── strategy/
│       ├── IStrategy.h
│       ├── SweepReversalStrategy.cpp
│       └── SweepReversalStrategy.h
└── tests/
    └── fixtures/
        └── replay_btc_5m_500bars.json
```

---

## Использование ООП

| Принцип | Реализация |
|---|---|
| Инкапсуляция | Основные модули скрывают состояние за публичными методами: `CandleStore`, `LiquidityMap`, `StructureEngine`, `ReplayDriver`. |
| Абстракция | Стратегии представлены интерфейсом `IStrategy`. |
| Полиморфизм | `SweepReversalStrategy` реализует `IStrategy` и используется через указатель на базовый интерфейс. |
| Композиция | `ReplayDriver` объединяет хранилище, детекторы, feature layer, режим рынка, стратегию и policy layer. |

Пример интерфейса стратегии:

```cpp
class IStrategy {
public:
    virtual ~IStrategy() = default;
    virtual std::string id() const = 0;
    virtual std::optional<StrategySignal> evaluate(const StrategyContext& ctx) const = 0;
};
```

---

## Использование STL

В проекте активно используется стандартная библиотека C++.

| STL | Где используется |
|---|---|
| `std::vector` | Свечи, уровни ликвидности, сигналы, рекомендации. |
| `std::string` | Символы, таймфреймы, описания, пути к файлам. |
| `std::optional` | Опциональные сигналы стратегии и структурные триггеры. |
| `std::array` | Фиксированный список включенных стратегий в replay. |
| `std::sort` | Сортировка свечей по времени. |
| `std::filesystem` | Создание директории `artifacts/`. |
| `std::ofstream` / `std::ifstream` | Чтение входного JSON и запись JSONL. |

---

## Разделение обязанностей

История репозитория разделена между двумя участниками.

| Участник | Зона ответственности |
|---|---|
| Виктор (`b3ly4ck`) | Конфигурация, хранение свечей, уровни ликвидности, структурная детекция, replay-инфраструктура, сохранение артефактов, финальная компактная версия. |
| Игорь (`igor-rah`) | Feature layer, определение режима рынка, стратегия, policy aggregation, интеграция и настройка рекомендаций. |

Логика разделения:

- Виктор отвечает за нижний слой: входные данные, market structure, replay и инфраструктуру запуска.
- Игорь отвечает за верхний слой: признаки, режим рынка, стратегию и принятие решения.

---

## Текущий функционал

Реализовано:

- replay исторических 5-минутных свечей `BTCUSDT`;
- сборка через CMake;
- загрузка YAML-конфига;
- загрузка JSON-фикстуры со свечами;
- хранение свечей в `CandleStore`;
- поиск swing high / swing low;
- отслеживание BOS / mBOS;
- расчет liquidity sweep;
- расчет признаков и рыночного режима;
- стратегия `SweepReversalStrategy`;
- агрегация финальной рекомендации;
- экспорт результата в JSONL.

Не реализовано в компактной версии:

- live-подключение к бирже;
- исполнение ордеров;
- GUI;
- отдельный исполняемый файл с unit-тестами;
- несколько одновременно активных стратегий;
- telemetry sessions directory.

---

## Стек технологий

| Слой | Технология |
|---|---|
| Язык | C++20 |
| Сборка | CMake 3.20+ |
| Конфиг | yaml-cpp |
| JSON | nlohmann/json |
| Вывод | JSONL artifacts |
| Данные | Локальная replay-фикстура |

---

## Примечание по безопасности

Программа формирует только аналитические рекомендации. Это не торговый бот: проект не работает с API-ключами, балансом, позициями и реальными ордерами.
