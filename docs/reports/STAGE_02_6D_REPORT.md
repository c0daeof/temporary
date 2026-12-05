# Stage 02.6d — Full Tick Lifecycle — Report

Дата: 2026-12-05.
Статус: на приёмке. Коммит не создавался.
Область: полный публичный `Simulation::tick(Controller&)`, noexcept Controller,
Sense→Decide→Move→Physiology→Death→Removal, tick counter. RNG/шум/нейросети/
генетика/размножение/среда не добавлялись.

## 1. Файлы

Изменено:
- `core/include/neuralworld/controller.h` — `decide(... ) const noexcept`.
- `core/include/neuralworld/simulation.h` — публичный `tick`, комментарии.
- `core/src/simulation.cpp` — полный tick.
- `tests/scripted_controller.h`, `tests/test_controller.cpp` — noexcept.
- `tests/CMakeLists.txt` — `test_tick.cpp`.
- `core/include/neuralworld/organism.h` — актуальные комментарии.
- `core/include/neuralworld/physiology_tuning.h` — move_cost без `(reserved)`.
- `docs/architecture/SIMULATION.md`, `MOVEMENT.md`, `ORGANISM_PHYSIOLOGY.md`,
  `CONTROLLER.md`, `SENSORS.md`, `STAGE_02_ORGANISM_DESIGN.md`,
  `TECHNICAL_BASELINE.md`.

Добавлено:
- `tests/test_tick.cpp`
- `docs/reports/STAGE_02_6D_REPORT.md`

`World` physics/stabilization, movement rules, Config/parser не менялись.

## 2. Итоговый публичный API

```cpp
Status Simulation::tick(Controller& controller);
std::uint64_t Simulation::tick_count() const;
const PhysiologyTuning& Simulation::physiology_tuning() const;
```

Controller:
- передаётся на каждый tick, не хранится в Simulation;
- не входит в `state_hash`;
- не получает World/Simulation;
- `decide(... ) const noexcept = 0`;
- обязан быть детерминированным; скрытое состояние, влияющее на решения,
  делает replay невозможным без его воспроизведения.

## 3. Точный порядок фаз

1. **Preflight** — read-only, все Active (включая мёртвых): world width != 0;
   id slot/generation; `physiology_is_valid`; `world_.body` существует; тело
   3×3.
2. **Sense** — Active living ascending slot: `gather_sensors` для всех до
   первого Controller вызова.
3. **Decide** — Active living ascending slot:
   `commands[slot] = controller.decide(sensors[slot], organism); present=1`.
4. **Move** — существующий `move_phase(commands,present,moved)`; validation до
   мутаций; blocked — штатный исход; intent обновляется; `moved=1` только после
   успешного `World::move_body`; stabilization сохраняется.
5. **Physiology** — Active living ascending slot:
   `advance_physiology(phys,tuning_, moved[slot] ? move_cost_per_tick : 0)`.
6. **Death marking** — Active `!alive` → `intent = None`; без removal.
7. **Removal** — Active `!alive` ascending slot: `remove_organism(id)`;
   World body удаляется, затем слот освобождается; stabilization сохраняется.
8. **tick_count_** — increment с насыщением на `UINT64_MAX`.

## 4. Preflight invariants

- `world_.width() != 0`.
- Для каждого Active (включая dead): `id.slot == slot`,
  `id.generation == slot.generation`, `physiology_is_valid`,
  `world_.body(body) != nullptr`, `body.width==3 && body.height==3`.
- Invalid → `InvalidArgument`, Controller не вызывается, World/organisms/hashes/
  tick counter не меняются.

## 5. Movement cost

`advance_physiology(..., activity_cost_milli)`:
- basal cost каждый living tick;
- `tuning_.move_cost_per_tick` только при `moved[slot] == 1`;
- blocked и None — 0;
- default: basal 10, move 20; successful tick: energy −30, blocked/None −10;
- формулы starvation/regen/clamp/age/death не дублируются и не меняются.

## 6. Physiology/death/removal

- Все living проходят Physiology до death marking/removal.
- Death при health=0; death marking сбрасывает `intent=None`.
- Dead-at-start валидируются preflight, но не Sense/Decide/Move/Physiology.
- Removal ascending slot; body удаляется до освобождения слота; stabilization
  после каждого удаления; более поздние удаления видят изменения.
- `active_organisms_` уменьшается; generation не сбрасывается.

## 7. Tick counter

- `tick_count_` uint64, после create 0.
- Успешный tick +1; failed tick не меняет.
- Saturating на `UINT64_MAX`; при максимуме биологические фазы продолжаются.
- Tick без организмов — успешный и инкрементирует.
- Входит в `state_hash` с Stage 02.6c.

## 8. Failure/atomicity contract

| Отказ | Simulation mutation | Controller вызван | Counter |
|---|---|---|---|
| Invalid/uninitialized/Preflight | Нет | Нет | Не меняется |
| Sense failure | Нет | Нет | Не меняется |
| Invalid command в Move validation | Нет | Да (все living) | Не меняется |
| Move unexpected failure | Возможны частичные moves/intents | Да | Не меняется |
| Physiology/Death | Ошибок нет | Да | — |
| Removal unexpected failure | Возможны частичные removals | Да | Не меняется |
| Полный успех | Все фазы | Да | +1 saturating |

Blocked — не ошибка. Rollback нет; после частичного invariant failure caller
должен остановить run. Состояние Controller не хэшируется и не откатывается.

## 9. Тесты

31 новый тест `tests/test_tick.cpp`; всего **227** тестов.

Покрыто: tick без организмов; счётчик +1/последовательно/saturating; ошибки без
инкремента; uninitialized/stale body/invalid id/invalid physiology/wrong body
size без Controller; Sense/Decide до Move (pre-move Sensors, одинаковый World
hash при decide); ascending Controller order; dead/inactive skip; все 8
направлений; movement cost success vs blocked vs None; basal для всех living;
regen; starvation; health clamp; age; death+removal; dead-at-start removal без
Controller; multiple deaths; survivor physiology до removal; soil stabilization
после removal; invalid MoveDir и invalid later command без мутаций; determinism
двух Simulation; 500-tick run; slot-order conflict; counter на ошибке.

Review-коррекция добавила `tick_preflight_validates_dead_slot_before_removal`:
dead-at-start (`alive=false`, `health=0`) с испорченным BodyId → preflight
`InvalidArgument` до Controller/removal; Controller не вызван; Simulation/World
hashes и tick counter неизменны; слот остаётся Active.

## 10. Валидация (фактические результаты)

- GCC 15.2.0 Release: 0 warnings/errors; CTest 2/2; **227 tests passed**.
- Clang 22.1.3 Release: 0 warnings/errors; CTest 2/2; 227 passed.
- ASan+UBSan Debug: 0 warnings/errors; CTest 2/2; 227 passed; без находок.
- ESP32-C6 compile-only: 7/7 Core sources OK, 0 warnings; `simulation.o` 20 928 B.
- ESP32-S3 compile-only: 7/7 OK, 0 warnings; `simulation.o` 25 204 B.
- GCC/Clang tick determinism: identical output; 10 ticks:
  `tick=10 hash=10840546540394632470`; id0 pos 129,60 E=79720; id1 pos 133,60
  E=79700; age=10; intents E.

Runtime MCU/RAM не измерялся.

## 10.1. Review-коррекции

- `MOVEMENT.md`: убрано «публичного tick нет / Controller не вызывается»;
  указано, что move_phase вызывается из tick.
- `CONTROLLER.md`: убрано «движение/intent не реализованы»; описано обновление
  intent Move-фазой и death marking.
- `ORGANISM_PHYSIOLOGY.md`: удаление тела больше не «ответственность будущей
  Simulation»; указана Removal-фаза Stage 02.6d.
- `SENSORS.md`: подтверждено использование Sensors в Sense-фазе tick.
- Добавлен регрессионный тест `tick_preflight_validates_dead_slot_before_removal`.
- Биологическая логика и World physics не изменялись.

## 11. Память/ограничения

- Staging в tick: `Sensors[32]` 2048 B, `ActionCommand[32]` 32 B, `present[32]`
  32 B, `moved[32]` 32 B → ~2144 B локально. Это оценка, не stack watermark.
- `sizeof(Simulation)` = 3688 B (без изменений с 02.6c); `PhysiologyTuning` 32 B.
- Нет динамических контейнеров/FP/RNG/unordered/pointer-order в tick.
  `Status::error` может аллоцировать `std::string` только на exceptional paths.
- Controller не хранится; его состояние не хэшируется. Replay требует
  одинакового детерминированного Controller.
- Dead-at-start не получает physiological update; это проверяется структурно —
  после removal поля слота обнулены, поэтому отдельная наблюдаемая проверка
  невозможна.
- Неинъектируемые unexpected move/removal failures не тестировались (нужны
  production hooks); контракт задокументирован.
- RNG/шум/нейросети/генетика/размножение/среда/GUI не реализованы.

## 12. Подтверждения

- Все незакоммиченные изменения Stage 02.1–02.6c сохранены.
- Git history operations (commit/push/reset/rebase/stash/amend) не выполнялись.
- Stage 03 не начат.
