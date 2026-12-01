#pragma once

#include "rust/cxx.h"
#include <cstdint>

namespace librepad {

int32_t run_qt_app(rust::Slice<const rust::String> args);

}  // namespace librepad
