#pragma once

namespace kr {

/// Engine version as "major.minor.patch" (from the CMake project version). Thread-safe.
[[nodiscard]] const char* engineVersionString();

} // namespace kr
