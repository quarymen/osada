# План: модульная архитектура + Lua-плагины (ZoneEngine)

> Конспект-план внедрения. Выполняется строго по шагам, каждый шаг заканчивается
> точкой «Готовность». Никакой магии: каждый шаг защищён существующим selftest
> `ZE_SELFTEST=1 ./zone-engine --frames 500` + новыми проверками.

Текущее состояние (зафиксировано 28.12):

- `src/engine.hpp` — 3415 строк, класс `Engine` содержит сцену, рендер, физику,
  оружие, инвентарь, HUD, игровой цикл. Остальные заголовки — `inline`-методы
  этого класса (включённые из engine.hpp в середине и в конце файла).
- Вся игра — одна единица трансляции: `engine.hpp` → `main.cpp` + платформенный
  слой (`platform_mac.mm` / `platform_sdl.cpp`).
- `soldier_ai.hpp` обращается к ~15 полям/методам Engine (101 точка связности),
  `house.hpp` инклюдит engine.hpp целиком.
- Сборка карты — ~400 строк кода в `main.cpp` (дома, КПП, автобус, вышка, заборы).
- Сборка: `cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release && cmake --build build/native -j`.
  Под macOS arm64 собирается чисто (только deprecation-warnings OpenGL).
- Тест: `ZE_SELFTEST=1 ./build/native/zone-engine --frames 200` → exit 0.

---

## Целевая картина

```
┌────────────────────────────────────────────────────────────┐
│ Platform (SDL2 / Cocoa)  — уже изолирован, не трогаем       │
├────────────────────────────────────────────────────────────┤
│ ze::Engine  — оркестратор: владеет подсистемами и модулями  │
│   ze::Scene      (геометрия, коллизии, traceScene, groundY) │
│   ze::Renderer   (скины, меши, куллинг, draw, HUD)          │
│   ze::AssetStore (TGA/OBJ/WAV: файл → fallback)             │
│   ze::LuaHost    (sol2: уровни, плагины, хуки)              │
│   Modules: SoldierModule, TankModule, FieldGunModule, ...   │
│     каждый — IModule, общается через IGameWorld             │
└────────────────────────────────────────────────────────────┘
        ▲                                   ▲
   levels/*.lua  (данные уровней)    plugins/*/plugin.lua
```

Два уровня модульности:

- **A. Подсистемы C++** — Engine распиливается на классы с интерфейсами.
  Новый объект/поведение = новый класс модуля + регистрация.
- **B. Lua-слой** — уровни и плагины как данные/скрипты, **без пересборки**.

---

## Общие инварианты (на все шаги)

1. После каждого шага: `ZE_SELFTEST=1 ./zone-engine --frames 500` → exit 0.
2. Никакого изменения геймплея/баланса/карты на рефакторинг-шагах.
   Внешнее поведение бинарника неотличимо.
3. Новые зависимости — только header-only или вендорятся в `third_party/`,
   без системных `brew install` в обязательном порядке.
4. Коммитим после каждой точки «Готовность».

---

## Шаг 0. Подготовка инструментов (без изменения кода)

Что делаем:

- Создать ветку `feature/lua-plugins`.
- Вендорить в `third_party/`:
  - `third_party/lua/` — исходники Lua 5.4 (https://lua.org/ftp/lua-5.4.x.tar.gz,
    берём только `src/*.c`, `src/*.h`, удаляем `lua.c` и `luac.c` — нам нужна
    только библиотека).
  - `third_party/sol2/include/` — sol2 single-include (`sol/sol.hpp`).
- Добавить в `CMakeLists.txt`:
  ```cmake
  file(GLOB LUA_SRC third_party/lua/src/*.c)
  add_library(lua STATIC ${LUA_SRC})
  target_include_directories(lua PUBLIC third_party/lua/src)
  add_library(sol2 INTERFACE)
  target_include_directories(sol2 INTERFACE third_party/sol2/include)
  target_link_libraries(zone-engine PRIVATE lua sol2)
  ```
  (На macOS для `dlopen` у lua может понадобиться `${CMAKE_DL_LIBS}` — линкуем
  при необходимости.)

Готовность:

- [ ] `third_party/lua`, `third_party/sol2` в репозитории, проект собирается.
- [ ] В `main.cpp` временно создаётся `sol::state lua; lua.script("print('lua ok')");` —
      в консоли selftest видно `lua ok`.
- [ ] Selftest зелёный.

---

## Шаг 1. LuaHost: минимальный скриптовый слой

Цель: внутри движка работает `ze::LuaHost`, умеющий выполнить файл и отдать ошибку.

Правки:

1. Новые файлы:
   - `src/lua_host.hpp` — объявление:
     ```cpp
     namespace ze {
     class LuaHost {
     public:
         LuaHost();
         ~LuaHost();
         bool runFile(const char* path, std::string* error = nullptr);
         bool runString(const char* code, std::string* error = nullptr);
         // далее по мере роста API
         sol::state lua_;
     };
     }
     ```
   - `src/lua_host.cpp` — реализация (единственный .cpp, кто инклюдит sol.hpp
     напрямую; остальные модули видят только LuaHost).
2. `CMakeLists.txt`: `target_sources(zone-engine PRIVATE src/lua_host.cpp)`.
3. `Engine` получает член `LuaHost luaHost_;`, инициализируется в конструкторе.

Готовность:

- [ ] `ZE_LUA_TEST=1` env → engine выполняет `scripts/selftest.lua`
      (`assert(1+1==2)`, печать версии Lua), selftest зелёный.
- [ ] Ошибка в скрипте (временно подсунуть `error("boom")`) → пишется в stderr,
      игра НЕ падает (секьюрный `safe_script`).

---

## Шаг 2. Bindings: мир в Lua (только чтение + спавн)

Цель: Lua-скрипт может читать состояние мира и строить геометрию через
существующий публичный API Engine (addBox/addQuad/addCylinderX/...).

Правки (всё в `src/lua_host.cpp` + объявления в `lua_host.hpp`):

1. Binding-объект `world`, передаётся в скрипт как глобальная таблица/userdata:
   ```cpp
   // чтение
   world.groundY(x, z) -> float
   world.traceScene(origin, dir, range) -> dist | nil
   // построение сцены (прокси к публичным add* Engine)
   world.box{center={x,y,z}, size={x,y,z}, skin="concrete", collides=true}
   world.quad{a={...}, b={...}, c={...}, d={...}, skin="brick"}
   world.cylinderX{center={...}, radius=, width=, sides=, skinA=, skinB=}
   world.terrain{halfSize=, cells=, skin=, seed=}
   world.spawn{x=, z=, yaw=}          // setSpawn
   world.soldier{x=, z=, patrolX=, patrolZ=, role="assault"}
   world.tank{x=, z=, yawDeg=}
   world.fieldGun{x=, z=}
   world.house{x=, z=, w=, d=, h=, variant=N}
   world.skin(name, pathOrNil, uvScale)  // addSkinFromFile + процедурный fallback
   ```
   Vec3 в Lua — таблица `{x=,y=,z=}`; в C++ конвертируем через `sol::table`.
2. `Engine` получает метод `bool loadLevelScript(const char* path)`:
   вызывает `luaHost_.runFile`, затем — если скрипт определил `function bake() end` —
   вызывает её.
3. Скрипт выполняется **до** `bake()` движка (геометрия копится как раньше).

Готовность:

- [ ] `scripts/smoke_level.lua`: строит 3 бокса + террейн + спавн; запуск
      `./zone-engine --level scripts/smoke_level.lua --frames 300` → exit 0.
- [ ] Selftest без `--level` работает как раньше (обратная совместимость).

---

## Шаг 3. Уровень «Деревня» переносится в Lua

Цель: `main.cpp` теряет ~400 строк раскладки карты; карта — данные.

Правки:

1. Новый файл `levels/village.lua` — **механический** перенос вызовов из
   `main.cpp` 1:1 (КПП, 10 домов, автобус, вышка, заборы, пушки, снаряжение,
   скины). Никаких «улучшений» — только перенос.
   Автобус и прочие составные объекты оформляем Lua-функциями:
   ```lua
   local function buildBus(x, z) ... end
   buildBus(-8.0, -29.3)
   ```
2. `main.cpp`: вместо кода раскладки — `g_eng->loadLevelScript("levels/village.lua")`.
   Процедурные скины (buspaint, небо, grass-тонирование) пока остаются в C++
   (вынос в Lua — шаг 3.1, отдельным коммитом).
3. Добавить флаг `--level <path>` (PlatformOptions уже пробрасывает argv? нет —
   добавить разбор в `main()` до `gameInit`).

Защита от регрессии:

- [ ] Реализовать `ZE_DUMP_SCENE=<path>`: после `bake()` сериализовать все
      коллайдеры/боксы в JSON (`box: pos+size+skin`). Прогнать ДО переноса,
      сохранить как golden-файл `tests/golden/village_scene.json`.
- [ ] После переноса дамп должен совпасть (порядок допустимо другой, множество
      и параметры — идентичны; сравнение — скрипт `tools/compare_scene.py`).

Готовность:

- [ ] `ZE_SELFTEST=1 ./zone-engine --frames 500` → exit 0.
- [ ] Скриншот-последнего-кадра идентичен эталону (если в CI есть эталон; иначе
      глазами + сравнение с дампом).
- [ ] `tests/golden/village_scene.json` совпадает.
- [ ] `main.cpp` сократился до инициализации движка и загрузки скрипта уровня.

---

## Шаг 4. Плагины: загрузчик + хуки событий

Цель: `plugins/*/plugin.lua` подхватываются автоматически и могут реагировать
на события игры.

Правки:

1. События в движке (C++-структуры, кладутся в очередь):
   ```cpp
   struct GameEvent {
       enum Type { Kill, Shot, Pickup, SoldierSpotted, PlayerDamaged, Victory, Defeat };
       Type type;
       Vec3 pos; int value; std::string tag;  // по смыслу события
   };
   ```
   Точки эмиссии: убийство солдата, выстрел, подбор предмета, конец волны/игры.
2. Загрузчик в `LuaHost::loadPlugins("plugins")`:
   - скан папки, для каждого `plugin.lua` — отдельный `sol::state`;
   - sandbox: убираем `os`, `io` (оставляем `math`, `string`, `table`);
   - передаём тот же `world`-API + `events`;
   - вызываем `function init(world)` если есть.
3. Каждый кадр: `plugin.update(dt)`; каждое событие: `plugin.on_event(ev)`
   (ev — Lua-таблица `{type="kill", pos={...}, ...}`).
4. Ошибки плагина → stderr + авто-выключение плагина (не роняют игру).

Формат плагина:

```
plugins/
  score_board/
    plugin.lua   -- init(world), update(dt), on_event(ev)
```

Пример `plugin.lua`:
```lua
local score = 0
function init(world) print("score_board loaded") end
function on_event(ev)
  if ev.type == "kill" then score = score + 1 end
end
function update(dt) end
```

Готовность:

- [ ] `plugins/` в репо с примером `hello/plugin.lua`, печатающим загрузку.
- [ ] Плагин `tests/plugin_bad.lua` с `error()` на старте → игра живёт,
      selftest зелёный, ошибка в stderr.
- [ ] Тест-плагин считает kills через `on_event` — проверяем счётчик через
      печать в stderr в конце selftest.
- [ ] Sandbox: `io.open` недоступен из плагина (проверка тестом).

---

## Шаг 5. Интерфейсы: IScene / IModule (рефакторинг Engine)

Цель: разорвать «божественный класс». Делается ПОСЛЕ Lua-слоя, инкрементально,
по одной подсистеме за коммит.

Порядок (каждый пункт — отдельный коммит, selftest зелёный):

1. `ze::IScene` — интерфейс геометрии:
   ```cpp
   struct IScene {
       virtual void addBox(const Vec3& c, const Vec3& s, int skin, bool collides) = 0;
       virtual void addQuad(...) = 0;
       virtual void addCollider(const Vec3& c, const Vec3& s) = 0;
       virtual float groundY(float x, float z) const = 0;
       virtual float traceScene(Vec3 o, Vec3 d, float range, Vec3* surf=nullptr) const = 0;
       virtual int skinId(const std::string& name) const = 0;
   };
   ```
   `house.hpp` переводим на `IScene&` — перестаёт инклюдить engine.hpp.
2. `IModule` + регистрация (см. схему выше). SoldierSystem выносится первым:
   перестаёт быть методами Engine, становится `class SoldierModule : public IModule`.
   Engine хранит `std::vector<std::unique_ptr<IModule>>`.
3. Аналогично: TankModule, FieldGunModule, EquipmentModule, Destruction(частицы/кратеры).
4. Renderer: вынос скинов/мешей/draw из Engine в `ze::Renderer`
   (последним — это самая большая связность с draw-кодом).

Правила рефакторинга:

- На каждом коммите: внешнее поведение идентично (selftest + `--dump-scene`).
- `soldier_ai.hpp` не переписываем, только переносим: методы → методы модуля,
  обращения к `soldiers_` → к своему состоянию, к сцене → через `IScene&`.
- Не менять математику, баланс, порядок обновлений (порядок важен для
  детерминизма).

Готовность (по каждому коммиту и в конце шага):

- [ ] `house.hpp` не инклюдит `engine.hpp`.
- [ ] `SoldierModule` — отдельный заголовок+трансляция, собирается в своём .cpp.
- [ ] Selftest + dump-scene идентичны golden.
- [ ] Можно убрать `soldier*` из сборки (`#if 0` на регистрацию) — игра
      компилируется и запускается без солдат (проверка модульности).

---

## Шаг 6. Тесты: юнит + Lua + golden

1. **Catch2** (vendored single-header) + `tests/unit/`:
   - `test_math.cpp`, `test_scene.cpp` (IScene на моках/реальной сцене),
   - `test_soldier_ai.cpp` — логика AI на мок-IScene, без окна.
   CMake: `enable_testing()` + `add_executable(unit_tests ...)`.
2. **Lua-тесты** `tests/lua/`:
   - `tests/lua/run_tests.sh` → `./zone-engine --level tests/lua/level.lua
     --frames 300` + скриптовые `assert(...)` (см. Шаг 2).
3. **Golden-scene** (`--dump-scene`) — в CI: сгенерированный JSON сравнивается
   с `tests/golden/village_scene.json`.
4. **CI (GitHub Actions)**:
   ```yaml
   - build
   - ZE_SELFTEST=1 ./zone-engine --frames 500
   - ./zone-engine --dump-scene out.json && python tools/compare_scene.py out.json tests/golden/village_scene.json
   - ctest (unit_tests)
   - tests/lua/run_tests.sh
   ```

Готовность:

- [ ] `ctest` зелёный локально; `compare_scene.py` падает при искажении карты
      (проверить, подправив один бокс в тестовой копии уровня).

---

## Шаг 7 (опционально). Hot-reload плагинов

- По клавише (например F9) или по mtime `plugin.lua`: пересоздать sol::state
  плагина и вызвать `init` заново.
- Состояние плагина не сохраняется (документировать), или плагин сам хранит
  его через `world.store` (key-value, переживает reload).
- Защита: reload не чаще раза в 2 секунды.

Готовность: правка `plugin.lua` (изменить печать) видна в игре после F9 без
перезапуска.

---

## Итоговая карта файлов (после всех шагов)

```
third_party/lua, third_party/sol2, third_party/catch2
src/
  engine.hpp/.cpp        — оркестратор (тонкий)
  scene.hpp/.cpp         — геометрия/коллизии        (IScene)
  renderer.hpp/.cpp      — скины/меши/отрисовка
  asset_store.hpp/.cpp   — TGA/OBJ/WAV + fallback
  lua_host.hpp/.cpp      — sol2, world-API, плагины
  modules/soldier*.hpp/.cpp, tank, field_gun, equipment, house...
levels/village.lua       — карта «Деревня» (бывший main.cpp)
plugins/<name>/plugin.lua
tests/{unit,lua,golden,tools}
```

## Что осознанно НЕ делаем

- Не переходим на современный OpenGL/Vulkan в рамках этого плана (отдельная тема).
- Не выносим в Lua горячие пути (рендер, трассировка, физику) — только данные
  уровня и событийная логика.
- Не меняем геймплей/баланс — рефакторинг поведенчески нейтрален.

---

# Статус выполнения (28.12, ветка feature/lua-plugins)

| Шаг | Статус | Коммит |
|---|---|---|
| 0. Вендор Lua+sol2, CMake | ✅ | d8a9b96 |
| 1. ze::LuaHost + safe_script | ✅ | b34e332 |
| 2. world.* bindings, --level | ✅ | 75201a6 |
| 3. Деревня в Lua, golden dump (байт-в-байт) | ✅ | 84a456a |
| 4. События + плагины + sandbox | ✅ | c81400c |
| 5. IScene (house отвязан), IModule, ZE_NO_SOLDIERS | ⚠️ частично | 4d8b6cb |
| 6. Catch2 + Lua-тесты + CI | ✅ | 7ca378d |

Отклонения от плана:
- Процедурные генераторы (заборы/деревья/сор/мусор) остались в C++ как
  библиотека world.* — иначе float-арифметика Lua меняла бы раскладку на
  последний бит. Декларативная часть карты — в Lua.
- Процедурные скины (buspaint, небо, камуфляж) остаются в main.cpp (п. 3.1
  плана) — перенос в Lua отложен.
- Событие Shot не эмитится (слишком частое); эмитятся Kill/Pickup/Victory/Defeat.
- Шаг 5: SoldierModule не выделен в отдельную трансляцию (AI завязан на ~15
  приватных полей Engine) — сделан задел: IScene + IModule + ZE_NO_SOLDIERS.
| 7. Авто-reload плагинов по mtime, world.store, демо zone_loot | ✅ | 1a97ea5 |
| Путь В: скриптовые сущности (EntityStore, world.spawnEntity, on_entity_think, entity_down, демо drone_patrol) | ✅ | — |
| Фиксы мира: деревья/мусор в участках (plots регистрируют сами объекты), перегенерация golden | ✅ | — |
