# Команда и план работы

Проект рассчитан на **двух человек**. Ниже — разделение, которое позволяет работать параллельно и не блокировать друг друга.

## Роли

### A. Сеть и сервер

- `src/net/` — сокеты, framing, `PacketStream`;
- `src/core/include/gamza/protocol.h`, `src/core/src/protocol.cpp` — формат сообщений;
- `src/server/src/sim.cpp` — авторитетная симуляция;
- `src/server/src/server.cpp` — accept/recv/tick/broadcast;
- VPS, `.deb`-пакет, проброс порта, туннели;
- интеграционные проверки `tools/probe_server.py`, два клиента.

### B. Клиент и графика

- `src/client/src/renderer.cpp` — PS1-рендер, HUD, миникарта, эффекты;
- `src/client/src/app.cpp` — меню, ввод, камера, пауза;
- `src/client/src/session.cpp` — интерполяция, предикт, события;
- `src/client/CMakeLists.txt`, raylib, окно.

### Вместе

- `src/core/src/core.cpp` — генерация, коллизии, бой;
- тесты;
- баланс, демо, README;
- код-ревью друг друга (хотя бы по одному PR).

## План коммитов (пример)

| Этап | Коммит | Кто |
|---|---|---|
| 1 | `chore: cmake skeleton, core dll, doctest` | оба |
| 2 | `feat(core): deterministic dungeon generation + validation` | A |
| 3 | `feat(core): collision, melee, protocol` | A |
| 4 | `feat(net): winsock/posix sockets and framing` | A |
| 5 | `feat(server): sim world, snapshots, embedded host` | A |
| 6 | `feat(client): menu, session, interpolation` | B |
| 7 | `feat(client): ps1 renderer, models, hud` | B |
| 8 | `feat: two-player revive, gate, floor transitions` | оба |
| 9 | `test: core/protocol/sim coverage` | A |
| 10 | `docs: demo, networking, screenshots` | B |
| 11 | `build: deb packaging, presets, portable windows folder` | A |

## Как делить время

1. **День 1–2:** каркас CMake, core DLL, протокол, генерация. Оба согласуют структуры `Snapshot`/`Input`.
2. **День 3–4:** серверный тик и клиентский цикл параллельно. Заглушка клиента может рисовать куб и слать ввод.
3. **День 5–6:** рендер, HUD, монстры, бой, воскрешение.
4. **День 7:** тесты, сеть между машинами, туннель, демо-сценарий.
5. **Перед сдачей:** чистая сборка, скриншоты, прогон DEMO.md, репетиция 5 минут.

## Правила, которые спасают проект

- Не менять формат протокола без обновления `kVersion` и тестов.
- Любая игровая формула — в `gamza_core`, а не в рендере.
- Клиент никогда не доверяет своим HP/урону: только снапшот.
- Перед демо — `ctest` и два клиента на localhost.
- Все пароли/адреса — только в env, не в коде.

## Что сказать на защите про распределение

> «Мы разделили проект по вертикали: один человек отвечал за ядро, сеть и сервер, второй — за клиент, рендер и UX. Общие контракты — `core.h` и `protocol.h` — фиксировали заранее, поэтому работали параллельно. Тесты и CMake писали вместе».
