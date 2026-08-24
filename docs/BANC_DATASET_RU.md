# Загрузка и подготовка BANC v888

## Что означает «установить dataset»

BANC v888 — зафиксированный научный снимок connectome мозга, вентральной
нервной цепочки и соединяющего их шейного коннектива взрослой мухи. В FlyLab
используются два разных состояния данных:

1. **скачаны** — исходные файлы сохранены в `data/local/banc-v888/raw/`;
2. **импортированы** — исходники преобразованы в проверенный FlyLab bundle.

Наличие трёх исходных файлов ещё не означает, что модель готова к запуску.
Команда `flylab-import-banc` декодирует Feather через изолированный pyarrow
adapter, а C++-часть создаёт provenance, строго проверяет canonical bundle и
атомарно публикует его только после успешной проверки.

## Зафиксированный источник

Для воспроизводимых экспериментов используется публичный snapshot BANC v888 из
Google Cloud Storage авторов проекта. Те же материалы опубликованы в
[Harvard Dataverse](https://doi.org/10.7910/DVN/7WTH1N). Интерактивный просмотр
и актуальные Codex-экспорты доступны на
[странице BANC в Codex](https://codex.flywire.ai/?dataset=banc).

Для первого FlyLab-импорта нужны:

| Файл | Назначение | Проверенный размер |
|---|---|---:|
| `banc_888_meta.feather` | ID, типы, классы, координаты и другая информация о нейронах | 57 503 026 байт |
| `banc_888_edgelist_simple_v2.feather` | направленный neuron-to-neuron edgelist публикации | 305 250 378 байт |
| `banc_888_neurotransmitter_prediction_v2.csv` | предсказания нейромедиаторов и confidence | 21 107 592 байта |

Версия edgelist `v2` соответствует публикации и согласована с доступными
нейромедиаторными предсказаниями. Не заменяйте её на `v3` внутри существующего
эксперимента без новой версии bundle и отдельного обоснования.

## Загрузка в Windows

Откройте PowerShell в корне репозитория:

```powershell
New-Item -ItemType Directory -Force `
  .\data\local\banc-v888\raw | Out-Null

Push-Location .\data\local\banc-v888\raw
```

Загрузите метаданные:

```powershell
curl.exe -L --fail --retry 5 -C - `
  -o banc_888_meta.feather `
  "https://storage.googleapis.com/lee-lab_brain-and-nerve-cord-fly-connectome/compiled_data/banc_888/banc_888_meta.feather"
```

Загрузите основной edgelist:

```powershell
curl.exe -L --fail --retry 5 -C - `
  -o banc_888_edgelist_simple_v2.feather `
  "https://storage.googleapis.com/lee-lab_brain-and-nerve-cord-fly-connectome/compiled_data/banc_888/banc_888_edgelist_simple_v2.feather"
```

Загрузите нейромедиаторные предсказания:

```powershell
curl.exe -L --fail --retry 5 -C - `
  -o banc_888_neurotransmitter_prediction_v2.csv `
  "https://storage.googleapis.com/lee-lab_brain-and-nerve-cord-fly-connectome/compiled_data/banc_888/banc_888_neurotransmitter_prediction_v2.csv"
```

`-C -` продолжает частично завершённую загрузку после обрыва соединения.

## Проверка установки

Проверьте имена и размеры:

```powershell
Get-ChildItem | Select-Object Name,Length,LastWriteTime
```

У обоих Feather-файлов должны присутствовать сигнатуры `ARROW1` в начале и
конце. Быстрая проверка через установленный WSL:

```powershell
wsl --cd "$PWD" bash -lc "head -c 6 banc_888_meta.feather"
wsl --cd "$PWD" bash -lc "head -c 6 banc_888_edgelist_simple_v2.feather"
```

Обе команды должны вывести `ARROW1`. Для локального журнала воспроизводимости
также сохраните SHA-256 после завершения загрузки:

```powershell
Get-FileHash .\banc_888_meta.feather -Algorithm SHA256
Get-FileHash .\banc_888_edgelist_simple_v2.feather -Algorithm SHA256
Get-FileHash .\banc_888_neurotransmitter_prediction_v2.csv -Algorithm SHA256
Pop-Location
```

Контрольные суммы следует записывать в локальный manifest конкретного импорта,
потому что они идентифицируют фактически использованные файлы.

## Установка BANC adapter

В Ubuntu/WSL из корня репозитория выполните один раз
`bash scripts/setup_banc_tools.sh`.

Скрипт создаёт изолированное окружение `out/tools/banc-venv` и устанавливает
зафиксированный `pyarrow`. Оно является генерируемым, исключено из Git и не
изменяет системный Python. После обновления `banc_tools/requirements.txt`
команду нужно повторить.

Соберите Linux-инструменты:

```bash
cmake --preset linux-cuda-debug
cmake --build --preset linux-cuda-debug
```

## Создание первого реального bundle

Selection-файл содержит стабильные `banc_888_id`, по одному на строку. В
проекте есть проверенная начальная selection для descending neuron DNp32:

```text
experiments/selections/banc_v888_dnp32_seed.txt
```

Импорт одного hop с защитными пределами:

```bash
./out/build/linux-cuda-debug/flylab-import-banc \
  data/local/banc-v888/raw \
  experiments/selections/banc_v888_dnp32_seed.txt \
  data/imported/banc-v888-dnp32-h1-n2000-v2 \
  --hops 1 \
  --max-neurons 2000 \
  --max-edges 100000 \
  --minimum-synapses 5
```

Конвертер:

- соединяет edgelist именно по `banc_888_id`, а не неоднозначному `root_id`;
- допускает только proofread/roughly-proofread neurons с `root_position_nm`;
- ранжирует соседей по максимальному incident synapse count и затем ID;
- удаляет self-connections;
- использует `norm` — долю полного входа postsynaptic neuron — как вес;
- записывает исходные SHA-256, selection policy и weight policy в metadata;
- отказывается перезаписывать существующий output.

Положительные normalized weights пока не кодируют возбуждающий или тормозный
знак. Нейромедиаторная статистика сохраняется в provenance, но назначение знака
связи требует отдельной проверенной модели и не должно выводиться только из
названия нейромедиатора.

Проверка созданного bundle:

```bash
./out/build/linux-cuda-debug/flylab-inspect-bundle \
  data/imported/banc-v888-dnp32-h1-n2000-v2 --steps 50
```

Проверенный baseline содержит 173 neurons, 662 edges, 0 isolated
neurons, 0 self-loops и checksum `334766b5cde1e3c9`.

## CPU, CUDA и API-тест

Один manifest используется для обоих backend:

```bash
./out/build/linux-cuda-debug/flylab-benchmark \
  experiments/banc_v888_dnp32_engineering.json \
  --backend cpu --trace-stride 5 --repeats 5 --warmup 1

./out/build/linux-cuda-debug/flylab-benchmark \
  experiments/banc_v888_dnp32_engineering.json \
  --backend cuda --device cuda:0 --trace-stride 5 --repeats 5 --warmup 1
```

Оба запуска должны завершиться с одинаковым bundle checksum и близким
`self_evidence`. Полный API/worker/artifact smoke:

```bash
bash scripts/banc_smoke_test.sh
```

Smoke требует локальный imported bundle, выполняет CUDA-run, проверяет конечные
значения activity и координаты в `network.json`, затем останавливает процессы.

## Запуск из Windows-клиента

После первого импорта исходные Feather-файлы при каждом эксперименте читать не
нужно. Запустите `Start-FlyLab.cmd`, выберите доступную серверную GPU в настройках, а во
вкладке «Эксперимент» выберите профиль
`BANC v888 — DNp32, один переход`. Поля заполнятся автоматически:

| Поле | Значение |
|---|---|
| Dataset ID | `banc` |
| Версия | `v888` |
| Network bundle | `data/imported/banc-v888-dnp32-h1-n2000-v2` |
| Количество нейронов | `173` |
| Входной local index | `0` (DNp32) |
| Выходной local index | `152` (CB3219) |
| Leak / Gain | `0.2` / `0.8` |
| Шаги / stride | `50` / `5` |

Клиент отправляет только небольшой manifest. Bundle остаётся на Linux-сервере.
Первый запуск после старта worker валидирует и разбирает bundle; следующие
запуски с тем же путём используют граф из RAM-кэша. Перезапуск worker очищает
этот кэш.

После завершения выберите run во вкладке «Запуски и логи», затем откройте
«Объект и сигналы». Клиент загрузит реальные координаты, 173 neurons, 662 edges
и десять записанных кадров активности.

## Что пока не скачивать

Для первого графового эксперимента не нужны:

- `banc_888_synapses_v2_enriched.parquet` с отдельными синапсами;
- neuron meshes и SWC skeletons;
- all-to-all influence shards;
- объёмы электронной микроскопии и registration templates.

Эти продукты будут подключаться отдельными этапами, когда FlyLab получит
морфологический viewer и специализированные модели.

## Git и лицензия

`data/local/` исключена в `.gitignore`. Не переносите исходные BANC-файлы в
обычные отслеживаемые каталоги и не добавляйте их через `git add -f`.

При публикации результатов сохраняйте версию dataset, локальные checksums и
требуемое авторами цитирование. BANC v888 и правила работы с ним описаны в
[официальном BANC project](https://github.com/htem/BANC-project) и
[индексе data products](https://github.com/htem/bancpipeline#released-data-products).

## Что остаётся для полного BANC

Текущий baseline доказывает end-to-end путь на реальном связном подграфе. Для
полного connectome ещё нужны signed dynamics, несколько временных входов,
научные validation scenarios и server-side LOD/chunking больших артефактов.
