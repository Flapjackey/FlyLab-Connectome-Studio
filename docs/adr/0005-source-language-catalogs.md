# ADR 0005: Source TS catalogs with restart-based language selection

## Status

Accepted.

## Decision

All desktop UI text remains wrapped in Qt `tr()`. Reviewed Russian and English
Qt TS catalogs live under the top-level `languages/` directory. A small desktop
translator reads source/translation pairs directly, avoiding a Qt Linguist
toolchain requirement on the development machine.

The selected language is persisted in `QSettings` and applied before any window
is constructed on the next application start. Runtime retranslation is deferred
because the current hand-built widgets have no generated `retranslateUi()`
boundary; partial live translation would be misleading.

## Consequences

- Translators have one obvious, versioned directory containing all UI labels.
- The initial connection dialog and main window always use the same language.
- Catalog changes are available after rebuilding/copying resources, without
  compiling `.qm` files.
- A future generated UI layer may adopt standard `.qm` compilation and live
  retranslation without changing source strings.
