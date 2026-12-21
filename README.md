# ASHEN DEPTHS

**Кооперативный 3D-рогалик в эстетике PS1: два игрока, процедурные подземелья, низкополигональные монстры и честная сетевая игра через собственный TCP-протокол.**

Проект сделан без Qt. Стек намеренно «нишевый и родной»: **C++20 + raylib + WinSock2/POSIX sockets + CMake**. Вся игровая логика вынесена в динамическую библиотеку, сервер авторитетный, клиент — только ввод и рендер.

![Меню игры](docs/screenshot-menu.png)

![Кооперативная игра](docs/screenshot-game.png)

---

## Что реализовано

| Требование | Реализация |
|---|---|
| Простейший графический интерфейс | Полноценное окно raylib: меню, поля имени/адреса/порта, HUD, миникарта, экран паузы, эффекты |
| 3D и стилистика PS1 | Низкополигональные модели, рендер в **480×270** с nearest-neighbor апскейлом, скан-линии, виньетка, туман, ограниченная палитра |
| Кооп на двоих | Общий забег, второй игрок подключается в любой момент, воскрешение павшего союзника, общий переход на следующий этаж |
| Процедурная генерация | Комнаты + коридоры + петли, сид, факелы, точки спавна монстров; клиент пересобирает ту же карту по сиду |
| Сборка через CMake | `CMakeLists.txt`, `CMakePresets.json`, `scripts/build-windows.ps1` |
| Динамическая библиотека | `gamza_core` (`libgamza_core.dll` / `.so`): RNG, генерация подземелий, коллизии, боевая математика, протокол |
| Unit-тесты | doctest, 22 теста / 5839 проверок, CTest |
| Переменные окружения | `GAMZA_SERVER_HOST`, `GAMZA_SERVER_PORT`, `GAMZA_PLAYER_NAME`, `GAMZA_AUTOHOST`, `GAMZA_AUTOCONNECT`, `GAMZA_SEED`, `GAMZA_BIND`, `GAMZA_MAX_PLAYERS` |
| Игра по сети | Авторитетный TCP-сервер, снапшоты 20 Гц, интерполяция, клиентский предикт, ping/RTT, отказ при переполнении |
| Разные сети | Сервер слушает `0.0.0.0`, клиенты подключаются наружу. Нужен публичный адрес/проброс порта или TCP-туннель — см. [docs/NETWORKING.md](docs/NETWORKING.md) |
| Кроссплатформенность | Windows (WinSock2) и Linux/macOS (POSIX). CMake сам подтягивает raylib через `find_package`/FetchContent на не-Windows |

---

## Быстрый старт (Windows)

Нужны **CMake ≥ 3.20**, **MinGW-w64 g++ с поддержкой C++20** и интернет только если raylib не найден локально. В репозитории уже лежит prebuilt raylib 5.5 для MinGW x64.

```powershell
cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe `
  -DCMAKE_MAKE_PROGRAM=C:/msys64/ucrt64/bin/mingw32-make.exe `
  -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
ctest --test-dir build --output-on-failure
```

Или одной командой:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1 -RunTests
```

Запуск:

```powershell
build\bin\gamza_game.exe      # клиент
build\bin\gamza_server.exe    # выделенный сервер (опционально)
```

`build\bin` — самодостаточная папка: `gamza_game.exe`, `gamza_server.exe`, `libgamza_core.dll`, `libwinpthread-1.dll`. Её можно скопировать на другую Windows-машину.

---

## Как играть вдвоём

### Вариант 1 — «HOST & PLAY» (проще всего)

1. Игрок A запускает `gamza_game.exe`, вводит имя и порт **7777**, нажимает **HOST & PLAY**. На его машине поднимается встроенный сервер, и он сразу оказывается в подземелье.
2. Игрок B запускает клиент, вводит **публичный IP игрока A** (или IP в локальной сети) и тот же порт, нажимает **JOIN GAME**.
3. Если Windows спросит про брандмауэр — разрешить входящие TCP-подключения для `gamza_game.exe`/`gamza_server.exe`.

> В одной локальной сети достаточно адреса вида `192.168.x.x`. Для игры через интернет нужен проброс TCP-порта на роутере или туннель — ниже.

### Вариант 2 — выделенный сервер

```powershell
build\bin\gamza_server.exe --port 7777 --seed 2026
```

Оба клиента нажимают **JOIN GAME** и вводят адрес сервера. Сервер можно держать на VPS/Linux (собирается нативно, в том числе как `.deb`), а клиентов — на Windows и Linux.

### Через интернет без белого IP

Самый простой способ — **Tailscale**: поставьте его на обе машины, войдите в один аккаунт, и хост вводит свой адрес `100.x.y.z`, который выдаёт `tailscale ip -4`. Второй игрок подключается к этому адресу и порту **7777**. Это настоящая игра через интернет, просто поверх приватного WireGuard-оверлея.

Вариант с публичной точкой входа — TCP-туннель:

```powershell
# на машине-хосте, рядом с запущенным сервером/игрой
ngrok tcp 7777
```

`ngrok` выдаст адрес вида `0.tcp.ngrok.io:12345`. Второй игрок вводит **хост** `0.tcp.ngrok.io` и **порт** `12345`.

В проекте есть готовый скрипт, который сам поднимает сервер, ngrok и печатает адрес:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/host-public.ps1 -LaunchClient
```

Если уже нажали **HOST & PLAY**, добавьте `-NoServer`. Подробнее: [docs/NETWORKING.md](docs/NETWORKING.md).

---

## Управление

| Клавиша | Действие |
|---|---|
| `W A S D` | Движение относительно камеры |
| Мышь | Третье лицо, обзор |
| ЛКМ | Удар мечом по дуге |
| `Space` | Рывок с неуязвимостью (тратит выносливость) |
| `Shift` | Бег (тратит выносливость) |
| `E` | Воскрешение союзника (удерживать рядом с павшим) |
| `Esc` | Пауза / освободить курсор |
| `Q` (в паузе) | Выйти в меню |
| `F11` | Полный экран |

**Цель этажа:** убить всех монстров, найти открывшиеся врата (фиолетовая метка на миникарте) и войти в них. Оба игрока переносятся на следующий, более сложный этаж. Если оба пали — этаж перезапускается.

---

## Переменные окружения

| Переменная | Где | По умолчанию | Смысл |
|---|---|---|---|
| `GAMZA_SERVER_HOST` | клиент | `127.0.0.1` | Адрес сервера |
| `GAMZA_SERVER_PORT` | клиент/сервер | `7777` | TCP-порт |
| `GAMZA_PLAYER_NAME` | клиент | `WANDERER` | Имя в лобби/HUD |
| `GAMZA_AUTOHOST=1` | клиент | выкл. | Сразу поднять встроенный сервер и войти |
| `GAMZA_AUTOCONNECT=1` | клиент | выкл. | Сразу подключиться к `GAMZA_SERVER_HOST` |
| `GAMZA_SEED` | сервер/хост | случайный | Детерминированный сид подземелья |
| `GAMZA_BIND` | сервер | `0.0.0.0` | Интерфейс прослушивания |
| `GAMZA_MAX_PLAYERS` | сервер | `2` | 1..2 |

Пример запуска сразу в игру (удобно для скриншотов/автотестов):

```powershell
$env:GAMZA_AUTOHOST="1"; $env:GAMZA_SERVER_PORT="7777"; $env:GAMZA_SEED="2026"
build\bin\gamza_game.exe
```

---

## Как устроено

```
gamza_game (raylib) ──TCP──┐
                           ├── gamza_server_lib ── gamza_core (DLL)
gamza_server (headless) ───┘                         │
                                                     └── gamza_tests (doctest)
```

- **`gamza_core`** — динамическая библиотека. В ней нет ни raylib, ни сокетов:
  - `generateDungeon(seed, floor)` — комнаты, коридоры, факелы, спавны;
  - `moveWithCollision` — circle-vs-grid коллизии со скольжением и sub-stepping;
  - `inMeleeArc`, `rollMeleeDamage`, `lineOfSight`;
  - `protocol.cpp` — сериализация сообщений (little-endian, bounds-checked).
- **`gamza_net`** — статическая библиотека: кроссплатформенные сокеты, length-prefixed framing, неблокирующие `PacketStream`.
- **`gamza_server_lib`** — авторитетная симуляция 30 Гц и цикл сервера. Одна и та же библиотека используется выделенным сервером и кнопкой «HOST & PLAY» (встроенный сервер в отдельном потоке).
- **`gamza_game`** — raylib-клиент: меню, ввод, интерполяция снапшотов, предикт локального игрока, PS1-рендер, HUD.

Сервер владеет HP, уроном, ИИ, дропом, воскрешениями и переходом этажей. Клиент не может «начитерить» урон: он присылает только оси движения, yaw и битовую маску кнопок.

Подробности: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md), [docs/NETWORKING.md](docs/NETWORKING.md).

---

## Кроссплатформенность

Код не содержит Windows-only игровой логики. Сетевой слой разделён на WinSock2 и POSIX, raylib работает на Windows/Linux/macOS.

**Linux (Ubuntu/Debian), клиент + сервер + `.deb`:**

```bash
sudo apt install build-essential cmake git dpkg-dev \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
bash scripts/build-linux-deb.sh
sudo apt install ./dist/ashen-depths_*.deb
gamza_game
gamza_server --port 7777
```

Скрипт собирает проект, запускает тесты и создаёт `.deb` в `dist/`. В пакет входят `/usr/bin/gamza_game`, `/usr/bin/gamza_server`, `libgamza_core.so*`, `.desktop`-ярлык и документация. Если raylib не установлен системно, CMake скачает raylib 5.5 через `FetchContent` (нужен интернет на этапе конфигурации). На macOS — те же команды CMake, зависимости через Homebrew (`brew install cmake raylib`).

**Сборка без пакета (Linux):**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

**Linux-сервер без GUI (VPS):**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DGAMZA_BUILD_CLIENT=OFF -DGAMZA_BUILD_TESTS=OFF
cmake --build build -j
./build/bin/gamza_server --port 7777
```

Демонстрация требования «Windows + другая ОС»: на Windows запускается клиент, на Linux — второй клиент (или Linux-сервер + Linux-клиент). Пошаговый сценарий: [docs/DEMO.md](docs/DEMO.md).

---

## Тесты

```powershell
ctest --test-dir build --output-on-failure
# или
build\bin\gamza_tests.exe
```

22 теста, 5839 assertions. Проверяются:

- детерминизм PCG32 и генерации подземелий;
- связность всех комнат, достижимость врат и спавнов для 48 карт;
- коллизии, скольжение у стен, отсутствие туннелирования;
- melee-дуга, критический урон, масштабирование от этажа;
- round-trip всех сетевых сообщений, битые/обрезанные пакеты, лимиты;
- framing: частичные кадры, склейка, неверная длина;
- серверная симуляция: посадка двух игроков, отказ третьему, движение, дисконнект, детерминизм.

---

## Структура проекта

```
src/core/       динамическая библиотека: математика, генерация, протокол
src/net/        сокеты, framing, PacketStream
src/server/     SimWorld, GameServer, main
src/client/     App, Session, Renderer (raylib)
tests/          doctest
third_party/    raylib 5.5 (Windows prebuilt), doctest
packaging/      .desktop для Linux-пакета
docs/           архитектура, сеть, демо, скриншоты
scripts/        сборка Windows/Linux, запуск и туннель
```

---

## Команда (до 2 человек)

| Роль | Зона ответственности |
|---|---|
| **Сетевой/серверный разработчик** | `sim.cpp`, `server.cpp`, `net.cpp`, протокол, интеграция, `.deb`/VPS |
| **Клиент/графика** | `renderer.cpp`, `app.cpp`, `session.cpp`, PS1-стиль, HUD, ввод |
| **Вместе** | `gamza_core`, CMake, тесты, генерация, баланс, демо |

Разделение и план коммитов: [docs/TEAM.md](docs/TEAM.md).

---

## Ограничения и честные оговорки

- Сетевой транспорт — **TCP**: надёжно и просто для студенческого проекта, но при плохом канале возможны задержки. Для соревновательного шутера нужен был бы UDP + rollback.
- Максимум **2 игрока** — это осознанное ограничение кооп-дизайна и протокола.
- Нет звука и внешних ассетов: вся геометрия и текстуры процедурные, шрифт — встроенный raylib.
- Anti-cheat отсутствует; сервер валидирует ввод, но не является защищённой коммерческой системой.
- Локально проверена сборка **Windows / MinGW**. Linux/macOS-пути собираются из общего кода; на Linux есть готовый скрипт сборки `.deb` (`scripts/build-linux-deb.sh`). Для сдачи используйте сценарий из [docs/DEMO.md](docs/DEMO.md).

---

## Лицензии

Код проекта — MIT (см. `LICENSE`). raylib распространяется по zlib-лицензии, doctest — по MIT; тексты находятся в `third_party/`.
