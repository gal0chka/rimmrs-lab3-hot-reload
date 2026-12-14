#include "plugin_api.h"

#include <cstring>

extern "C" int plugin_api_version() {
    return kCartPluginApiVersion;
}

extern "C" int calculate_discount(
    const CartItem*,
    std::size_t,
    double,
    DiscountResult*,
    char* error_buffer,
    std::size_t error_buffer_size) {
    const char* message = "TEST_RUNTIME_ERROR";
    if (error_buffer_size > 0) {
        std::strncpy(error_buffer, message, error_buffer_size - 1);
        error_buffer[error_buffer_size - 1] = '\0';
    }
    return 7;
}
