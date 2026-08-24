#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace flylab {

[[nodiscard]] std::vector<std::string> parse_csv_row(std::string_view line);
[[nodiscard]] std::string escape_csv_field(std::string_view value);

}  // namespace flylab
