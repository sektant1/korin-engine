#pragma once

#include "vimkorin/imgui/inspector.hpp"

namespace vimkorin::imgui {
bool valid_field(const Field&, const FieldValue&);
bool step_field(const Field&, FieldValue&, std::size_t&, char32_t);
bool draw_field(const Field&, FieldValue&, std::size_t&, bool focus);
bool input_string(const char*, std::string&);
}
