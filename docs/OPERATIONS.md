# Запуск, логи и очистка

## Обычный локальный запуск

После первоначальной сборки выполните `Start-FlyLab.cmd`. Launcher:

1. выбирает установленный Ubuntu/WSL-дистрибутив;
2. запускает `flylab-server` и `flylab-worker`;
3. ждёт успешный API handshake;
4. открывает Windows-клиент;
5. останавливает серверные процессы после закрытия клиента.

## Каталоги

| Каталог | Содержимое | Хранить в Git |
|---|---|---:|
| `out/build/` | CMake-сборки и зависимости | нет |
| `out/runtime/` | временные PID и служебные файлы | нет |
| `runs/` | manifests, события и результаты запусков | нет |
| `logs/runtime/` | журналы сервера и worker | нет |
| `logs/desktop/` | журналы Windows-клиента | нет |
| `data/local/` | исходные datasets | нет |
| `data/imported/` | подготовленные серверные bundles | нет |
| `data/examples/` | маленькие проверенные fixtures | да |
| `experiments/` | воспроизводимые manifests | да |
| `profiles/` | каталог моделей без самих данных | да |

## Где искать ошибку

- `logs/runtime/server.log` — API, handshake и очередь;
- `logs/runtime/worker.log` — загрузка bundle и вычисления;
- `logs/desktop/` — действия и ошибки интерфейса;
- вкладка «Запуски и логи» — история конкретного запуска.

## Ручной запуск процессов

Из корня репозитория в Ubuntu:

```bash
bash scripts/start_server_stack.sh
```

Остановка:

```bash
bash scripts/stop_server_stack.sh
```

Для принудительного выбора сборки задайте, например:

```bash
FLYLAB_SERVER_PRESET=linux-server-debug bash scripts/start_server_stack.sh
```

## Безопасная очистка

Сначала закройте клиент и остановите server/worker. Предварительный просмотр:

```powershell
.\scripts\clean_workspace.ps1 -WhatIf
```

Обычная очистка:

```powershell
.\scripts\clean_workspace.ps1
```

Она удаляет runs, логи, runtime metadata и тестовые изображения, но сохраняет
готовые сборки в `out/build` и реальные bundles в `data/imported`.

Параметр `-Deep` дополнительно удаляет только регенерируемые отладочные файлы и
устаревшие build-артефакты. Перед ним всегда используйте `-WhatIf`.

## Кэш модели

Первый запуск после старта worker проверяет и разбирает подготовленный bundle.
Следующие эксперименты с тем же dataset, путём и количеством нейронов используют
граф из RAM. Перезапуск worker очищает кэш. Исходные Feather-файлы BANC при
обычном эксперименте не читаются.

## Пароли и секреты

Установочные скрипты могут интерактивно запросить пароль Ubuntu для `sudo`.
Никогда не сохраняйте пароль, токен GitHub, API-ключ или приватный сертификат в
исходниках, manifests, `.env`, launcher или логах.
