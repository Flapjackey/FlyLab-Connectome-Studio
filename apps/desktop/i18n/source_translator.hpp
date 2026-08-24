#pragma once

#include <QHash>
#include <QTranslator>

namespace flylab::desktop {

class SourceTranslator final : public QTranslator {
 public:
  explicit SourceTranslator(QObject* parent = nullptr);

  [[nodiscard]] bool load_language(const QString& language_code, QString& error);
  [[nodiscard]] QString translate(const char* context, const char* source_text,
                                  const char* disambiguation = nullptr,
                                  int count = -1) const override;

 private:
  QHash<QString, QString> translations_;
};

[[nodiscard]] QString normalized_language_code(const QString& value);
[[nodiscard]] QString language_display_name(const QString& language_code);

}  // namespace flylab::desktop
