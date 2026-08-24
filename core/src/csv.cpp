#include "flylab/core/csv.hpp"

#include <stdexcept>
#include <utility>

namespace flylab {

std::vector<std::string> parse_csv_row(std::string_view line) {
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  if (line.starts_with("\xEF\xBB\xBF")) line.remove_prefix(3);
  std::vector<std::string> fields;
  std::string field;
  bool quoted = false;
  bool quote_closed = false;
  for (std::size_t index = 0; index < line.size(); ++index) {
    const char value = line[index];
    if (quoted) {
      if (value == '"') {
        if (index + 1 < line.size() && line[index + 1] == '"') {
          field.push_back('"');
          ++index;
        } else {
          quoted = false;
          quote_closed = true;
        }
      } else {
        field.push_back(value);
      }
    } else if (value == ',') {
      fields.push_back(std::move(field));
      field.clear();
      quote_closed = false;
    } else if (value == '"' && field.empty() && !quote_closed) {
      quoted = true;
    } else {
      if (quote_closed) throw std::invalid_argument{"characters after closing CSV quote"};
      field.push_back(value);
    }
  }
  if (quoted) throw std::invalid_argument{"unterminated quoted CSV field"};
  fields.push_back(std::move(field));
  return fields;
}

std::string escape_csv_field(const std::string_view value) {
  if (value.find_first_of(",\"\r\n") == std::string_view::npos) return std::string{value};
  std::string result{"\""};
  for (const char character : value) {
    if (character == '"') result.push_back('"');
    result.push_back(character);
  }
  return result + '"';
}

}  // namespace flylab
