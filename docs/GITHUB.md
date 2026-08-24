# Подготовка FlyLab Connectome Studio к GitHub

## Что публикуется

В репозиторий входят:

- исходный код C++, CUDA и ограниченного Python runner;
- CMake/vcpkg manifests;
- небольшие синтетические fixtures;
- профили моделей без самих datasets;
- переводы, документация и тесты.

В репозиторий не входят:

- каталоги сборки;
- логи и результаты запусков;
- локальные настройки IDE;
- пароли, ключи и сертификаты;
- исходные или импортированные полные данные коннектома.

Эти правила закреплены в `.gitignore` и дополнительно проверяются скриптом.

## Проверка перед коммитом

В PowerShell из корня репозитория:

```powershell
.\scripts\check_translations.ps1
.\scripts\check_repository.ps1
git diff --check
git status --short
```

Убедитесь, что в статусе нет `out/`, `runs/`, `logs/`, `data/local/`
или `data/imported/`.

Дополнительная проверка уже отслеживаемых файлов:

```powershell
git ls-files | Select-String '^(out|runs|logs|data/local|data/imported)/'
git ls-files | ForEach-Object {
    $item = Get-Item -LiteralPath $_ -ErrorAction SilentlyContinue
    if ($item -and $item.Length -gt 50MB) { $item.FullName }
}
```

Обе команды не должны выводить подозрительные файлы.

## Название репозитория

Рекомендуемое публичное название проекта:

- название продукта: **FlyLab Connectome Studio**;
- GitHub slug: `flylab-connectome-studio`;
- краткое описание: `Local C++/CUDA studio for reproducible Drosophila connectome experiments`.

Короткий внутренний префикс `flylab` сохраняется в executable, namespace и
API. Это не требует рискованного массового переименования исходного кода.

## Отдельная ветка публикации

Текущий репозиторий уже инициализирован, поэтому повторно выполнять `git init`
не нужно. Создайте ветку:

```powershell
git switch -c release/public-preview-0.1
```

Подготовьте коммит:

```powershell
git add .
git diff --cached --stat
git diff --cached --check
git status --short
git commit -m "Prepare FlyLab Connectome Studio public preview"
```

Перед `git commit` обязательно просмотрите список файлов. Команда `git add .`
безопасна только после успешного preflight и ручной проверки.

## Создание или переименование репозитория

На GitHub создайте пустой private-репозиторий
`flylab-connectome-studio`. Не добавляйте через веб-интерфейс второй README,
`.gitignore` или лицензию — соответствующие файлы должны прийти из текущей
ветки.

Если старый remote уже настроен, замените URL:

```powershell
git remote set-url origin https://github.com/Flapjackey/FlyLab-Connectome-Studio.git
git remote -v
git push -u origin release/public-preview-0.1
```

После проверки ветки на GitHub создайте Pull Request в `main`.

Pull Request автоматически запускает `.github/workflows/quality.yml`: проверку
документации/переводов на Windows runner и CPU-сборку с тестами на Ubuntu.

Перед первой публичной историей дополнительно выполните:

```powershell
.\scripts\check_public_history.ps1
```

Эта проверка просматривает не только текущее дерево, но и metadata авторов и
все доступные Git commits. Если она обнаружила старый пользовательский путь или
локальный hostname, новый обычный commit проблему не удалит: потребуется новая
чистая история. Не выполняйте force-push, пока не сохранена резервная ветка и не
проверен новый корневой commit.

## Лицензия

Проект распространяется на условиях PolyForm Noncommercial License 1.0.0.
Она разрешает некоммерческое использование, изменение и распространение в
пределах своих условий. Коммерческое использование требует отдельного
письменного разрешения правообладателя. Проект следует описывать как
`source-available`, а не как OSI Open Source.

Лицензия исходного кода не распространяется автоматически на BANC и другие
внешние datasets. Их файлы не следует коммитить даже при использовании Git LFS.

## Большие файлы и релизы

GitHub не предназначен для build-кэшей и полных connectome exports. Готовые
клиентские и серверные пакеты в будущем следует прикладывать как GitHub Release
assets. Данные модели хранятся на сервере или в специализированном dataset/object
storage, а в Git остаются инструкции, версия, checksums и профили.
