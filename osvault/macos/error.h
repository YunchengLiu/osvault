#pragma once
#include <MacTypes.h>
#include <system_error>

namespace osvault::detail {

    // Retain native statuses where no generic code describes the same failure
    [[nodiscard]] std::error_code native_error(OSStatus status);

} // namespace osvault::detail
