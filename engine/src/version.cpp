#include "korin/engine/version.h"

#ifndef KR_VERSION_STRING
#error "KR_VERSION_STRING must be defined by engine/CMakeLists.txt"
#endif

namespace kr {

const char* engineVersionString() {
    return KR_VERSION_STRING;
}

} // namespace kr
