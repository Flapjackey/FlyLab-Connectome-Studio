#include "flylab/core/csv.hpp"

#include <cassert>
#include <stdexcept>

int main() {
  const auto fields = flylab::parse_csv_row("\xEF\xBB\xBF\"root,id\",\"type \"\"A\"\"\",role\r");
  assert(fields.size() == 3);
  assert(fields[0] == "root,id");
  assert(fields[1] == "type \"A\"");
  assert(fields[2] == "role");
  assert(flylab::escape_csv_field("type, A") == "\"type, A\"");
  assert(flylab::parse_csv_row(flylab::escape_csv_field("type, A")).front() == "type, A");
  bool rejected = false;
  try {
    static_cast<void>(flylab::parse_csv_row("\"unterminated"));
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  assert(rejected);
}
