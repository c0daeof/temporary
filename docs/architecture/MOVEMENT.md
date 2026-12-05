# NeuralWorld — Movement Phase (Stage 02.5b + 02.6b outcome reporting)

Версия: 1.1 (реализовано).
Документ описывает private `Simulation::move_phase` — применение уже
подготовленных `ActionCommand` с явным отчётом о фактических перемещениях.
Полный `Simulation::tick()` реализован и вызывает этот helper; movement cost
начисляется в physiology-фазе tick только по `moved[slot]`. RNG/шум/нейросети
не реализованы.

## 1. API и staging

```cpp
// simulation.h, private
Status move_phase(
    const std::array<ActionCommand, nw::kMaxOrganisms>& commands,
    const std::array<std::uint8_t, nw::kMaxOrganisms>& present,
    std::array<std::uint8_t, nw::kMaxOrganisms>& moved);
```

- Индекс массивов — organism slot (0..31).
- `present[slot]` ∈ {0,1}; проверяется для всех слотов.
- Каждый active и living организм обязан иметь `present[slot] == 1`.
  Отсутствующая команда — `InvalidArgument`, не `None`.
- Команды/present для inactive и dead игнорируются (кроме глобальной проверки
  present 0/1); dead не валидируется по command/BodyId.
- `commands`/`present` передаются по `const&`, `moved` — выходной массив по
  ссылке; хранилище fixed-capacity (32 байта команд + 32 байта present +
  32 байта moved).
- Tick physiology списывает `tuning.move_cost_per_tick` только при
  `moved[slot] == 1`; blocked и None не оплачиваются.
- `move_phase` private; вызывается из публичного `Simulation::tick()`.
  Controller не вызывается внутри move_phase и не хранится.
- `moved` полностью обнуляется при входе в функцию. `moved[slot] = 1` только
  после подтверждённого успешного `World::move_body()`.

### 1.1. Семантика moved

| Случай | moved[slot] |
|---|---|
| Успешный `World::move_body()` | 1 |
| `None` | 0 |
| Blocked (Soil/bounds/body) | 0 |
| Dead organism | 0 |
| Inactive slot | 0 |
| Invalid input (validation failure) | все элементы 0 |
| Неожиданная ошибка после частичных успехов | 1 для уже перемещённых, 0 для остальных |

Примеры: `None` → 0 без движения; blocked → intent обновлён, moved=0;
successful → позиция изменена, moved=1. При validation failure (`InvalidArgument`)
`moved` полностью нулевой, Simulation не изменена.

## 2. Validation pass (без мутаций)

Порядок:
1. `world_.width() == 0` → `InvalidArgument` (Simulation не инициализирована).
2. Все `present[i]` должны быть 0 или 1.
3. Для каждого active living организма по возрастанию slot:
   - `present[slot] == 1`, иначе `InvalidArgument`;
   - MoveDir — один из `None,N,NE,E,SE,S,SW,W,NW` (explicit switch), иначе
     `InvalidArgument`;
   - `organism.id.slot == slot` и `id.generation == slot.generation`;
   - `world_.body(organism.body)` существует;
   - тело ровно 3×3.
4. Dead/inactive пропускаются полностью.

Любая ошибка возвращается до первого intent/move: даже invalid в позднем слоте
не позволяет ранним организмам измениться.

## 3. Apply pass (ascending slot order)

Для каждого active living организма:
1. `organism.intent = commands[slot].move` — **до** попытки.
2. `None` → без перемещения.
3. `(dx,dy)` из explicit switch.
4. Текущая позиция из `world_.body`.
5. Candidate — 3×3 с top-left `(x+dx, y+dy)`.
6. `world_.can_place_body(candidate, organism.body)`:
   - `false` → штатная блокировка; intent уже обновлён; переход к следующему;
   - `true` → `world_.move_body(...)`.
7. После успешного `world_.move_body(...)` выставить `moved[slot] = 1`.
8. Неожиданный отказ `move_body` после успешного preflight → вернуть Status
   (нарушение инварианта); rollback не реализован. Уже выставленные `moved`
   предыдущих успешных перемещений сохраняются.

Успешный move сохраняет World stabilization (`move_body` вызывает
`stabilize()`); более поздние организмы видят изменённый World.

## 4. Направления и геометрия

| Dir | dx | dy |
|---|---:|---:|
| N  | 0 | -1 |
| NE | 1 | -1 |
| E  | 1 | 0 |
| SE | 1 | 1 |
| S  | 0 | 1 |
| SW | -1 | 1 |
| W  | -1 | 0 |
| NW | -1 | -1 |
| None | 0 | 0 (без движения) |

- Одна команда — ровно один шаг, весь 3×3.
- Final footprint: in bounds, только Empty, без пересечения тел.
- Нет tunnelling/teleport/multi-cell.
- Диагональ проверяет только final footprint; swept path не проверяется.
  Corner cutting разрешён, если final валиден; это осознанное следствие.
- `None` сбрасывает intent в None.

## 5. Детерминированные конфликты

- Обработка строго ascending organism slot; не по порядку построения массива.
- **Одинаковый/пересекающийся destination:** ранний успешный move меняет World,
  поздний видит тело и блокируется. Ранний blocked move не резервирует
  candidate; поздний может пройти, если его final footprint валиден относительно
  фактического World.
- **Swap:** невозможен. A целится в позицию B, B — в A; A блокируется телом B,
  B — всё ещё стоящим A; оба остаются, intents обновляются.
- **Освобождение:** 3×3 за один шаг не может полностью освободить старый
  footprint — новый всегда перекрывает его. Поздний организм может использовать
  только реально освобождённые клетки/колонку, если его final footprint не
  перекрывает новое положение раннего.
- **Точный старый footprint:** занять его вторым 3×3 в том же one-cell phase
  геометрически невозможно (любая валидная стартовая позиция второго тела
  перекрывает первое до/после move). Тест фиксирует ближайший валидный случай:
  target, перекрывающий новое положение, блокируется.
- Blocked movement — штатный исход, не Status-ошибка и без diagnostic.

## 6. Ошибки и инварианты

- `InvalidArgument` (до мутаций): неинициализированная Simulation, invalid
  presence, missing decision, invalid MoveDir, несовпадение OrganismId,
  stale/invalid BodyId, тело не 3×3. `moved` при этом полностью нулевой.
- Blocked — не ошибка; `moved=0`, intent обновляется.
- `move_body` failure после успешного preflight — invariant violation;
  возвращается Status, откат не выполняется, `moved` отражает уже выполненные
  перемещения.
- Валидация всех входов до apply исключает частичные изменения при invalid
  входе.

## 7. Хэши и состояние

- Успешный move меняет World hash (позиция тела, возможная стабилизация) и
  Simulation hash (intent + World).
- Blocked меняет только Simulation hash (intent), World hash неизменен.
- `None` при ненулевом intent меняет только Simulation hash; World неизменен.
- Invalid input — оба hash неизменны.
- Идентичные начальные состояния/команды → одинаковые позиции/intents/hashes.
- Порядок определяется slot, не порядком заполнения массивов.

## 8. Память, MCU, ограничения helper

- `commands`/`present`/`moved` — fixed `std::array` по 32; без динамических
  контейнеров, FP, RNG, timestamps, unordered и pointer-order.
- Нормальный success/blocked путь не аллоцирует. `Status::error` использует
  `std::string` и может аллоцировать только на exceptional/invalid путях.
- `World::move_body` вызывает full-map `stabilize` после каждого успешного move;
  это свойство helper’а, детерминированное, но не оптимизировалось.
- `move_phase` остаётся **private**. Публичный интерфейс полного шага —
  `Status Simulation::tick(Controller&)`.
- `move_phase` только применяет уже подготовленные команды: он не выполняет
  Sense/Decide, не вызывает Controller, не обновляет physiology/age, не
  выполняет death marking/removal. Эти фазы реализованы в полном tick
  (Stage 02.6d), а не в helper.
- Стоимость успешного движения начисляется physiology-фазой tick по
  `moved[slot]`, а не самим helper’ом.
- Runtime MCU/RAM не измерялись; проверка compile-only.
- Test seam: `tests/simulation_test_access.h` (friend) позволяет вызывать
  private move_phase и готовить controlled fixtures; публичный API не менялся.

## 9. Тесты

- Специфичные для `move_phase`: 33 теста `tests/test_movement.cpp`
  (включая 13 outcome-тестов Stage 02.6b).
- Полный tick: 31 тест `tests/test_tick.cpp` (Stage 02.6d), включая Sense/Decide
  staging, movement cost, physiology, death/removal и 500-tick determinism.
- Всего в проекте 227 тестов. Подробности: `STAGE_02_5B_REPORT.md`,
  `STAGE_02_6B_REPORT.md`, `STAGE_02_6D_REPORT.md`.
