#include "source_translator.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>

namespace flylab::desktop {
namespace {
QString catalog_path(const QString& language_code) {
  const auto filename = "flylab_" + language_code + ".ts";
  const QStringList roots{QCoreApplication::applicationDirPath() + "/languages",
                          QDir::currentPath() + "/languages",
                          QStringLiteral(FLYLAB_SOURCE_LANGUAGE_DIR)};
  for (const auto& root : roots) {
    const auto candidate = QDir{root}.filePath(filename);
    if (QFileInfo::exists(candidate)) return candidate;
  }
  return {};
}
}  // namespace

SourceTranslator::SourceTranslator(QObject* parent) : QTranslator(parent) {}

bool SourceTranslator::load_language(const QString& language_code, QString& error) {
  translations_.clear();
  const auto path = catalog_path(normalized_language_code(language_code));
  if (path.isEmpty()) {
    error = "language catalog not found: " + language_code;
    return false;
  }
  QFile input{path};
  if (!input.open(QIODevice::ReadOnly | QIODevice::Text)) {
    error = "cannot open language catalog: " + path;
    return false;
  }
  QXmlStreamReader xml{&input};
  QString source;
  QString translation;
  while (!xml.atEnd()) {
    xml.readNext();
    if (!xml.isStartElement()) continue;
    if (xml.name() == QStringLiteral("source")) source = xml.readElementText();
    if (xml.name() == QStringLiteral("translation")) {
      translation = xml.readElementText();
      if (!source.isEmpty() && !translation.isEmpty()) translations_.insert(source, translation);
      source.clear();
      translation.clear();
    }
  }
  if (xml.hasError()) {
    error = "invalid language catalog " + path + ": " + xml.errorString();
    translations_.clear();
    return false;
  }
  if (translations_.isEmpty()) {
    error = "language catalog is empty: " + path;
    return false;
  }
  return true;
}

QString SourceTranslator::translate(const char*, const char* source_text, const char*, int) const {
  const auto source = QString::fromUtf8(source_text);
  const auto translated = translations_.constFind(source);
  return translated == translations_.cend() ? QString{} : *translated;
}

QString normalized_language_code(const QString& value) {
  const auto normalized = value.trimmed().toLower();
  return normalized == "en" ? QString{"en"} : QString{"ru"};
}

QString language_display_name(const QString& language_code) {
  return normalized_language_code(language_code) == "en" ? QString{"English"} : QString{"Русский"};
}

}  // namespace flylab::desktop
