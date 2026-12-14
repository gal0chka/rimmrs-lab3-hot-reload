#include "plugin_api.h"

extern "C" int plugin_api_version() {
    return kCartPluginApiVersion;
}

extern "C" int calculate_discount(
    const CartItem*,
    std::size_t,
    double,
    DiscountResult* result,
    char*,
    std::size_t) {
    result->amount = 100.0;
    result->message = "TEST_PLUGIN_V1";
    return 0;
}
