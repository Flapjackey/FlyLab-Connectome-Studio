# FlyLab Connectome Studio

Локальная исследовательская среда для подготовки, запуска и визуального
анализа экспериментов на графах коннектома дрозофилы.

Проект состоит из нативного Windows-клиента на C++/Qt и вычислительного
Linux-сервера на C++ с CPU/CUDA backend. Python используется как ограниченный
язык описания экспериментов, но не хранит состояние численной модели.

> Статус: исследовательский прототип 0.1. Результаты текущей rate-модели нельзя
> считать подтверждённой биологической симуляцией или медицинским инструментом.

## Что уже работает

- подключение Windows-клиента к Linux-серверу через versioned gRPC API;
- CPU и CUDA-исполнение одной математической модели;
- выбор доступной серверной видеокарты и живая телеметрия GPU/VRAM;
- импорт проверенного среза BANC v888 с сохранением происхождения данных;
- каталог подготовленных моделей и повторное использование графа из RAM-кэша;
- control/perturbation эксперименты, история запусков и выгрузка артефактов;
- интерактивный просмотр графа, координат нейронов и записанной активности;
- редактор ограниченных Python-сценариев;
- русский и английский интерфейсы, подробные журналы и тесты.

## Как устроен проект

```text
Windows
└─ flylab-desktop     интерфейс, редактор, визуализация
        │ gRPC
Linux / WSL
├─ flylab-server      API, очередь и артефакты
├─ flylab-worker      CPU/CUDA-вычисления
└─ data/imported      подготовленные модели на сервере
```

Исходные наборы BANC не входят в Git-репозиторий. Они скачиваются отдельно,
один раз преобразуются в компактный bundle и остаются на вычислительном
сервере.

## Начало работы

Если вы впервые открыли проект, используйте
[пошаговую инструкцию](docs/GETTING_STARTED_RU.md). В ней отдельно описаны:

1. установка Git, Visual Studio, WSL/Ubuntu и vcpkg;
2. сборка Linux-сервера и Windows-клиента;
3. первый запуск демонстрационной сети;
4. подключение CUDA;
5. импорт и запуск BANC v888;
6. типичные ошибки.

После успешной первоначальной сборки локальный запуск выполняется двойным
щелчком по `Start-FlyLab.cmd`.

## Короткая проверка для разработчика

Из корня репозитория в Ubuntu:

```bash
cmake --preset linux-server-debug
cmake --build --preset linux-server-debug
ctest --preset linux-server-debug --output-on-failure
```

CUDA-вариант:

```bash
cmake --preset linux-cuda-debug
cmake --build --preset linux-cuda-debug
ctest --preset linux-cuda-debug --output-on-failure
bash scripts/cuda_smoke_test.sh
```

На Windows в Developer PowerShell:

```powershell
cmake --preset windows-desktop-debug
cmake --build --preset windows-desktop-debug
ctest --preset windows-desktop-debug --output-on-failure
```

Перед коммитом:

```powershell
.\scripts\check_translations.ps1
.\scripts\check_repository.ps1
git diff --check
```

## Документация

- [Навигация по документации](docs/README.md)
- [Установка для начинающих](docs/GETTING_STARTED_RU.md)
- [Работа с Windows-клиентом](docs/DESKTOP.md)
- [Загрузка BANC v888](docs/BANC_DATASET_RU.md)
- [Python-сценарии](docs/PYTHON_SCRIPTS_RU.md)
- [Установка на отдельный сервер](docs/DEPLOYMENT.md)
- [Публикация на GitHub](docs/GITHUB.md)
- [Архитектура и границы компонентов](docs/PROJECT_GUIDE.md)
- [Ограничения и план развития](docs/ROADMAP.md)
- [Как участвовать в разработке](CONTRIBUTING.md)
- [Политика безопасности](SECURITY.md)
- [Журнал изменений](CHANGELOG.md)

## Данные, безопасность и Git

Сборки, логи, запуски, локальные настройки и полные наборы коннектома исключены
через `.gitignore`. Не используйте `git add -f` для каталогов `out/`,
`runs/`, `logs/`, `data/local/` или `data/imported/`.

Текущий API предназначен для локальной машины или доверенной сети. До появления
TLS и аутентификации не открывайте порт сервера в Интернет.

## Название

Полное название: **FlyLab Connectome Studio**.

Рекомендуемое имя репозитория: `flylab-connectome-studio`.
Внутренние имена исполняемых файлов, namespace и API сохраняют короткий
префикс `flylab`.

## Лицензия

FlyLab Connectome Studio является **source-available** проектом и
распространяется на условиях
[PolyForm Noncommercial License 1.0.0](LICENSE). Некоммерческое использование,
изучение, изменение и распространение разрешены в пределах условий лицензии.
Коммерческое использование требует отдельного письменного разрешения
правообладателя.

Это не OSI Open Source лицензия, поскольку она ограничивает коммерческое
использование. Лицензия FlyLab не распространяется на BANC и другие сторонние
наборы данных или зависимости: для них действуют собственные условия.
