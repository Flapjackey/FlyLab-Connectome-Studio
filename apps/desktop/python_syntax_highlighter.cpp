#include "python_syntax_highlighter.hpp"

#include <QColor>
#include <QFont>
#include <QStringList>

namespace flylab::desktop {

PythonSyntaxHighlighter::PythonSyntaxHighlighter(QTextDocument* document)
    : QSyntaxHighlighter(document) {
  QTextCharFormat keyword;
  keyword.setForeground(QColor{"#c586c0"});
  keyword.setFontWeight(QFont::Bold);
  const QStringList keywords{
      "and",  "as",     "assert", "async",  "await",  "break",   "class",    "continue", "def",
      "del",  "elif",   "else",   "except", "False",  "finally", "for",      "from",     "global",
      "if",   "import", "in",     "is",     "lambda", "None",    "nonlocal", "not",      "or",
      "pass", "raise",  "return", "True",   "try",    "while",   "with",     "yield"};
  for (const auto& word : keywords)
    rules_.push_back({QRegularExpression{"\\b" + word + "\\b"}, keyword});

  QTextCharFormat comment;
  comment.setForeground(QColor{"#6a9955"});
  rules_.push_back({QRegularExpression{"#[^\\n]*"}, comment});

  QTextCharFormat string;
  string.setForeground(QColor{"#ce9178"});
  rules_.push_back({QRegularExpression{"('([^'\\\\]|\\\\.)*'|\"([^\"\\\\]|\\\\.)*\")"}, string});

  QTextCharFormat number;
  number.setForeground(QColor{"#b5cea8"});
  rules_.push_back({QRegularExpression{"\\b(0[xX][0-9a-fA-F]+|\\d+(\\.\\d+)?)\\b"}, number});
}

void PythonSyntaxHighlighter::highlightBlock(const QString& text) {
  for (const auto& rule : rules_) {
    auto matches = rule.pattern.globalMatch(text);
    while (matches.hasNext()) {
      const auto match = matches.next();
      setFormat(match.capturedStart(), match.capturedLength(), rule.format);
    }
  }
}

}  // namespace flylab::desktop
