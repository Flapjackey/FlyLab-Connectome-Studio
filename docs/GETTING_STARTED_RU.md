# Первый запуск FlyLab Connectome Studio

Эта инструкция рассчитана на пользователя, который раньше не собирал проекты
на C++ и не работал с WSL. Команды выполняются из корня репозитория — папки, где
находятся `CMakeLists.txt` и `Start-FlyLab.cmd`.

## 1. Что будет установлено

FlyLab использует две среды на одном или разных компьютерах:

- Windows: графический клиент;
- Ubuntu Linux: сервер и вычислительная модель;
- CUDA: необязательное ускорение на поддерживаемой NVIDIA GPU.

Для первого запуска достаточно CPU. CUDA и данные BANC можно подключить после
проверки демонстрационной сети.

## 2. Установка программ на Windows

Установите:

1. Git for Windows.
2. Visual Studio 2022 Community или новее.
3. В Visual Studio Installer выберите нагрузку «Разработка классических
   приложений на C++» и компоненты CMake/Ninja.
4. WSL с Ubuntu:

   ```powershell
   wsl --install -d Ubuntu
   ```

5. Перезагрузите Windows, если установщик WSL попросит это сделать.

Проверьте установку в новом окне PowerShell:

```powershell
git --version
cmake --version
wsl --status
wsl --list --verbose
```

## 3. Получение исходников

```powershell
git clone https://github.com/Flapjackey/FlyLab-Connectome-Studio.git
cd FlyLab-Connectome-Studio
```

Желательно хранить проект в коротком пути без кириллицы. Конкретная буква диска
и имя пользователя значения не имеют.

## 4. Зависимости Linux-сервера

Из PowerShell в корне проекта выполните:

```powershell
wsl --cd "$PWD" bash -lc "sudo apt update && sudo apt install --yes build-essential cmake ninja-build pkg-config libgrpc++-dev protobuf-compiler protobuf-compiler-grpc libprotobuf-dev nlohmann-json3-dev python3 python3-venv util-linux"
```

Пароль запрашивает Ubuntu для `sudo`. Пароль не нужно записывать в конфигурацию
FlyLab.

## 5. Первая CPU-сборка сервера

```powershell
wsl --cd "$PWD" bash -lc "cmake --preset linux-server-debug && cmake --build --preset linux-server-debug && ctest --preset linux-server-debug --output-on-failure"
```

Успешный результат заканчивается строкой `100% tests passed`.

## 6. Установка vcpkg

Windows-клиент получает Qt, gRPC и остальные C++-зависимости через vcpkg.
Установите vcpkg один раз в удобный пользовательский каталог:

```powershell
git clone https://github.com/microsoft/vcpkg.git "$env:USERPROFILE\vcpkg"
& "$env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat"
setx VCPKG_ROOT "$env:USERPROFILE\vcpkg"
```

Закройте PowerShell и откройте **Developer PowerShell for VS 2022**, чтобы
новая переменная `VCPKG_ROOT` стала доступна.

## 7. Сборка Windows-клиента

В Developer PowerShell перейдите в корень проекта и выполните:

```powershell
cmake --preset windows-desktop-debug
cmake --build --preset windows-desktop-debug
ctest --preset windows-desktop-debug --output-on-failure
```

Первая сборка может занять заметное время: vcpkg компилирует зависимости.
Повторные сборки используют кэш.

## 8. Запуск

Дважды щёлкните `Start-FlyLab.cmd` или выполните:

```powershell
.\Start-FlyLab.cmd
```

Launcher автоматически выбирает установленный Ubuntu-дистрибутив WSL,
запускает сервер и worker, проверяет API и открывает Windows-клиент. Если
CUDA-сборка отсутствует, используется CPU-сборка.

При нескольких WSL-дистрибутивах выбор можно задать перед запуском:

```powershell
$env:FLYLAB_WSL_DISTRIBUTION = "<имя из wsl --list --quiet>"
.\Start-FlyLab.cmd
```

## 9. Первый эксперимент

1. Откройте вкладку «Эксперимент».
2. Оставьте профиль `Демонстрация FlyLab — 5 нейронов`.
3. Нажмите «Проверить эксперимент».
4. Нажмите «Запустить контроль + возмущение».
5. Откройте «Запуски и логи» и дождитесь состояния `completed`.
6. Выберите завершённый запуск и перейдите в «Объект и сигналы».

Демонстрационная сеть проверяет инфраструктуру и интерфейс. Она не является
биологической моделью.

## 10. Подключение CUDA

После успешного CPU-запуска следуйте инструкции
[`CUDA.md`](CUDA.md). Кратко:

```powershell
wsl --cd "$PWD" bash -lc "bash scripts/install_cuda_toolkit.sh"
wsl --cd "$PWD" bash -lc "cmake --preset linux-cuda-debug && cmake --build --preset linux-cuda-debug && ctest --preset linux-cuda-debug --output-on-failure"
```

Перезапустите FlyLab. Доступная серверная GPU появится во вкладке «Настройки».

## 11. Подключение BANC v888

Полные данные коннектома не хранятся в Git. Инструкция по загрузке, проверке и
однократному импорту находится в [`BANC_DATASET_RU.md`](BANC_DATASET_RU.md).
После импорта выберите профиль `BANC v888 — DNp32, один переход`.

## 12. Где искать ошибки

- `logs/runtime/server.log` — запуск и ошибки API;
- `logs/runtime/worker.log` — выполнение модели;
- `logs/desktop/` — журнал Windows-клиента;
- вкладка «Запуски и логи» — события конкретного эксперимента.

Очистка временных данных после остановки FlyLab:

```powershell
.\scripts\clean_workspace.ps1 -WhatIf
.\scripts\clean_workspace.ps1
```

Скрипт сохраняет готовые сборки в `out/build`.

## 13. Частые проблемы

### `git` или `cmake` не найден

Закройте терминал после установки и откройте новый. Для Windows-сборки
используйте Developer PowerShell for VS 2022.

### Не задан `VCPKG_ROOT`

Повторите `setx VCPKG_ROOT ...`, затем откройте новый Developer PowerShell.

### Launcher не нашёл Ubuntu

Проверьте `wsl --list --verbose`. Запустите установленный дистрибутив вручную
хотя бы один раз и завершите создание Linux-пользователя.

### Сервер не собран

Повторите раздел 5. Для CUDA-сервера выполните команды из раздела 10.

### GPU видна в Windows, но недоступна в WSL

Проверьте `nvidia-smi` внутри WSL и следуйте [`CUDA.md`](CUDA.md). Не
устанавливайте Linux display driver внутрь WSL.

### BANC-профиль запускается с ошибкой пути

Сначала выполните импорт из [`BANC_DATASET_RU.md`](BANC_DATASET_RU.md). Клиент
не отправляет сотни мегабайт исходных данных на сервер: подготовленный bundle
должен уже находиться в указанной серверной папке.
