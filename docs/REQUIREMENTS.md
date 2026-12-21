# Соответствие требованиям задания

Ниже — каждый пункт дополнительного задания и конкретное место в проекте, где он закрыт.

## 1. Простейший графический интерфейс

**Где:** `src/client/renderer.cpp`, `src/client/app.cpp`.

- Меню: имя, адрес, порт, кнопки `HOST & PLAY`, `JOIN GAME`, `LEAVE THE DEPTHS`.
- HUD: здоровье, выносливость, панель союзника, миникарта, цель этажа, ping/FPS, подсказки.
- Пауза (`Esc`), полный экран (`F11`), экран падения.
- 3D-сцена в окне raylib, а не консоль.

**Проверка:** запустить `build\bin\gamza_game.exe`, сделать скриншот меню и игры.

## 2a. Сборка через CMake

**Где:** `CMakeLists.txt`, `CMakePresets.json`, `scripts/build-windows.ps1`.

- Цели: `gamza_core` (SHARED), `gamza_net` (STATIC), `gamza_server_lib`, `gamza_server`, `gamza_game`, `gamza_tests`.
- Кроссплатформенные ветки: vendored raylib на Windows, `find_package`/`FetchContent` на Linux/macOS.
- `ctest` зарегистрирован.

**Проверка:**

```powershell
cmake -S . -B build -G "MinGW Makefiles" `
  -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe `
  -DCMAKE_MAKE_PROGRAM=C:/msys64/ucrt64/bin/mingw32-make.exe
cmake --build build -j 8
```

## 2b. Функции в динамической библиотеке

**Где:** `src/core/CMakeLists.txt` (`add_library(gamza_core SHARED ...)`), `src/core/include/gamza/core.h`, `protocol.h`.

Экспортируются:

- `generateDungeon`, `validateDungeon`;
- `moveWithCollision`, `circleBlocked`, `lineOfSight`;
- `inMeleeArc`, `rollMeleeDamage`;
- `Rng::*`;
- `encode*`/`decode*` сетевых сообщений.

**Проверка:**

```powershell
Get-Item build\bin\libgamza_core.dll
objdump -p build\bin\libgamza_core.dll | findstr Export
```

`gamza_game.exe` и `gamza_server.exe` импортируют `libgamza_core.dll`; тесты линкуются с ней же. Это не «декоративная» DLL: без неё не работает ни генерация, ни бой, ни сеть.

## 2c. Unit-тесты

**Где:** `tests/test_core.cpp`, `tests/test_protocol.cpp`, `tests/test_sim.cpp`, `tests/test_main.cpp`.

- Фреймворк doctest (MIT, single header).
- 22 test case, 5839 assertions.
- Покрытие: RNG, генерация и связность 48 карт, коллизии/туннелирование, melee, урон, протокол, framing, серверная симуляция, дисконнект.

**Проверка:**

```powershell
ctest --test-dir build --output-on-failure
# либо
build\bin\gamza_tests.exe
```

## 2d. Данные из переменной окружения

**Где:** `src/client/app.cpp` (`envString`, `envFlag`), `src/server/src/main.cpp`.

| Переменная | Что делает |
|---|---|
| `GAMZA_SERVER_HOST` | адрес сервера по умолчанию |
| `GAMZA_SERVER_PORT` | порт клиента/сервера |
| `GAMZA_PLAYER_NAME` | имя игрока |
| `GAMZA_AUTOHOST` | сразу поднять встроенный сервер |
| `GAMZA_AUTOCONNECT` | сразу подключиться |
| `GAMZA_SEED` | сид подземелья |
| `GAMZA_BIND` | интерфейс сервера |
| `GAMZA_MAX_PLAYERS` | лимит игроков |

**Проверка:**

```powershell
$env:GAMZA_AUTOHOST="1"; $env:GAMZA_SERVER_PORT="7788"; $env:GAMZA_SEED="2026"
build\bin\gamza_game.exe
```

## 2e. Игра по сети между разными устройствами/сетями

**Где:** `src/net/`, `src/server/`, `src/client/session.cpp`.

- Собственный TCP-протокол с length-prefix, little-endian.
- Авторитетный сервер 30 Гц, снапшоты 20 Гц.
- До 2 игроков, отказ третьему, дисконнекты, ping/RTT.
- Встроенный сервер для `HOST & PLAY` и выделенный `gamza_server`.
- Кросс-сетевой сценарий: публичный IP + проброс TCP 7777, `ngrok tcp 7777`, `playit.gg` или VPS с Linux-сервером / `.deb`.

**Проверка:**

```powershell
# терминал 1
build\bin\gamza_server.exe --port 7777

# терминал 2
python tools\probe_server.py 127.0.0.1 7777

# два клиента
$env:GAMZA_AUTOCONNECT="1"; $env:GAMZA_SERVER_HOST="127.0.0.1"; $env:GAMZA_SERVER_PORT="7777"
build\bin\gamza_game.exe
```

Для демонстрации «разные сети»: хост в одной сети, второй игрок — в другой; сервер доступен по публичному адресу/туннелю. Пошагово: [NETWORKING.md](NETWORKING.md), [DEMO.md](DEMO.md).

## 3. Кроссплатформенность

**Где:**

- `src/net/src/net.cpp` — `_WIN32` (WinSock2) / POSIX (`arpa/inet.h`, `sys/socket.h`, `select`, `fcntl`);
- `CMakeLists.txt` — Windows prebuilt raylib, Linux/macOS `find_package`/`FetchContent`;
- `CMakeLists.txt`, `packaging/ashen-depths.desktop`, `scripts/build-linux-deb.sh` — сборка и CPack-пакет `.deb` для Linux;
- `docs/DEMO.md` — сценарий Windows + Linux.

**Важно:** локально в этом окружении собрана и проверена Windows-версия (MinGW g++ 15.1, OpenGL 3.3 Intel UHD 630). Linux/macOS-ветки собираются теми же исходниками; для сдачи используйте Linux-машину/виртуальную машину, соберите `.deb` через `scripts/build-linux-deb.sh` и пройдите сценарий из DEMO.md. Не заявляйте «проверено на Linux», если не запускали — лучше сказать «код кроссплатформенный, Windows проверен, Linux собирается и упаковывается в `.deb`».

## 4. Командный проект (до 2 человек)

- Роли и зоны ответственности: [TEAM.md](TEAM.md).
- Проект разделён так, чтобы два человека могли работать параллельно: `core` + `net` + `server` против `client` + `renderer`.
- Оба могут запускать тесты и демо.

---

## Чек-лист перед сдачей

- [ ] `cmake` конфигурируется с нуля в чистой папке.
- [ ] `ctest` зелёный.
- [ ] `libgamza_core.dll` лежит рядом с `.exe`.
- [ ] Два клиента видят друг друга, союзник отображается в HUD.
- [ ] Работает воскрешение (`E`) и переход этажа.
- [ ] Проверен запуск с `GAMZA_AUTOHOST=1`.
- [ ] Подготовлен публичный адрес/туннель для второй машины.
- [ ] Есть скриншоты меню/игры на случай проблем с сетью.
- [ ] На защите показаны CMake, DLL, тесты, env и сеть — по одному пункту.
