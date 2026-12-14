# SimulationSession: публичный API и интеграция

`SimulationSession` (`core/include/neuralworld/simulation_session.h`) — каноническая
точка интеграции `Simulation` и `NeuralController` для host-приложений (Desktop,
инструменты, тесты). Она не содержит биологических правил: вся биология остаётся
в `Simulation`, `World`, `Organism` и `NeuralController`.

## Владение и жизненный цикл

`SimulationSession` хранит:

- `Config config_`;
- `PhysiologyTuning tuning_`;
- `Simulation simulation_`;
- `NeuralController controller_`;
- флаг `initialized_`.

Объект non-copyable и non-movable. Создание и пересоздание выполняются только
через `create()` и `reset()`; `reset()` возвращает симуляцию к пустому состоянию
с теми же `config_`/`tuning_`, но не спавнит организмы и предметы. Начальную сцену
строит вызывающая сторона.

```cpp
static Status create(const SimulationSessionConfig& config,
                     SimulationSession& out);
Status reset();
Status tick();
```

`create()` принимает только штатную фабрику сетей (`NetworkFactory` с
`build_default_network`); пользовательская фабрика в v1 отклоняется. `tick()`
выполняет ровно один биологический tick, передавая внутренний `NeuralController`
в `Simulation::tick`.

## Спавн и удаление

```cpp
Status spawn_in_cave(const Physiology& initial, OrganismId& out);
Status spawn_initial_group(const Physiology& initial, std::uint32_t count,
                           OrganismId* out_ids, std::size_t out_capacity);
Status remove_organism(OrganismId id);
```

Это тонкие passthrough-вызовы соответствующих методов `Simulation`. Правила
размещения, атомарность группового спавна, generation и проверки физиологии
полностью определены в `Simulation`.

## Предметы (Stage 04.3-W)

```cpp
Status spawn_item(const ItemValue& value, int x, int y, ItemId& out);
Status remove_item(ItemId id);
```

Оба метода — тонкие passthrough-вызовы `Simulation::spawn_item` и
`Simulation::remove_item`. Они не добавляют собственную валидацию, не дублируют
правила предметов и не обходят физический слой:

- `spawn_item` проверяет значение через `item_value_is_valid`, границы мира,
  пустоту клетки, отсутствие тела и другого предмета; при ошибке `out`
  сбрасывается в невалидный `ItemId`.
- `remove_item` удаляет активный предмет по стабильному `ItemId`; для невалидного
  или устаревшего идентификатора возвращается ошибка.
- На неинициализированной сессии оба метода возвращают ошибку
  `InvalidArgument` (как и остальные операции).
- Успешный `spawn_item` меняет `World`, поэтому отражается в
  `simulation_hash()` и `state_hash()`; отдельного кэша или фиктивных счётчиков
  нет.

Методы нужны host-приложениям (например, Desktop World Viewer), чтобы строить
детерминированные сцены через тот же API, что и биологические операции, не
работая напрямую с `Simulation` и `NeuralController`.

## Read-only нейросеть

```cpp
const Network* network(OrganismId organism) const noexcept;
```

Возвращает `const Network*` только для организма, чья сеть уже связана штатным
`NeuralController`, иначе `nullptr`. Метод никогда не связывает, не вычисляет и
не изменяет контроллер. Изменяющего доступа к сети нет. Для диагностики и Viewer
используются `Network::neuron_at_slot`/`synapse_at_slot`,
`active_neuron_count`/`active_synapse_count`, schema-версии и
`input_channel_count()`/`output_channel_count()`.

Во время работы временного явного `Controller` (например, Desktop Move-источника)
NeuralController не вызывается, поэтому `network()` возвращает `nullptr`; это
честно отражает отсутствие связанной сети, а не подменяет её фиктивными данными.

## Хэши
```cpp
std::uint64_t simulation_hash() const noexcept; // Simulation::state_hash()
std::uint64_t controller_hash() const noexcept; // NeuralController::state_hash()
std::uint64_t state_hash() const noexcept;      // SIMU + NEUR + схема/seed
```

`state_hash()` объединяет схему, флаг инициализации, seed, домен `SIMU`,
`simulation_hash()`, домен `NEUR` и `controller_hash()`. Это диагностический
показатель, а не формат сохранения.

## Ограничения

- Публичного изменяющего доступа к `NeuralController` или `Simulation` нет;
  доступна только read-only сеть уже связанного организма.
- Snapshot v2 реализован
  ([`STAGE_04_6_DESIGN.md`](../stages/STAGE_04_6_DESIGN.md)): единственный
  формат v2, v1 отклоняется; Restore полностью заменяет target (любое прежнее
  содержимое, любые dims) и при ошибке оставляет target неизменным. Save/Load
  UI отсутствует; Desktop показывает только read-only diagnostics.
- Snapshot v3 (NWS3, format 3) реализован в Phase 1.2.4.1–1.2.4.5:
  `snapshot_measure_v3` и `snapshot_validate_v3` публичны; полный
  transactional restore (WORLD/ITEMS/PLANTS/SIMULATION/CONTROLLER,
  cross-checks, overlay rebuild, header/hash validation, `swap_sessions`)
  реализован внутренне (test-declared) без нового публичного API. FUNGI
  section отклоняется full restore. Save/Load UI отсутствует.
- Обходных путей изменения биологии через `SimulationSession` нет.
