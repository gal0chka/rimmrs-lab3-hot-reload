#include "plugin_api.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>

namespace {

// Измените, например, 0.10 на 0.25 и выполните `make plugin`.
// Основную программу пересобирать и перезапускать не нужно.
constexpr double kCoffeeDiscountRate = 0.10;
constexpr double kLargeOrderDiscountRate = 0.15;
constexpr double kLargeOrderThreshold = 2000.0;

void write_error(char* buffer, std::size_t size, const char* message) {
    if (buffer == nullptr || size == 0) {
        return;
    }
    std::strncpy(buffer, message, size - 1);
    buffer[size - 1] = '\0';
}

}  // namespace

extern "C" int plugin_api_version() {
    return kCartPluginApiVersion;
}

extern "C" int calculate_discount(
    const CartItem* items,
    std::size_t item_count,
    double subtotal,
    DiscountResult* result,
    char* error_buffer,
    std::size_t error_buffer_size) {
    try {
        if (items == nullptr || result == nullptr || subtotal < 0.0) {
            write_error(error_buffer, error_buffer_size, "Плагин получил некорректные данные корзины");
            return 1;
        }

        int coffee_count = 0;
        for (std::size_t index = 0; index < item_count; ++index) {
            if (std::strcmp(items[index].name, "Кофе") == 0) {
                coffee_count += items[index].quantity;
            }
        }

        if (subtotal >= kLargeOrderThreshold) {
            result->amount = subtotal * kLargeOrderDiscountRate;
            result->message = "Скидка 15% за заказ от 2000 рублей";
        } else if (coffee_count >= 2) {
            static thread_local char message[128];
            std::snprintf(
                message,
                sizeof(message),
                "Акция: скидка %.0f%% за две порции кофе",
                kCoffeeDiscountRate * 100.0);
            result->amount = subtotal * kCoffeeDiscountRate;
            result->message = message;
        } else {
            result->amount = 0.0;
            result->message = "Для этой корзины скидки нет";
        }

        return 0;
    } catch (const std::exception& exception) {
        write_error(error_buffer, error_buffer_size, exception.what());
        return 2;
    } catch (...) {
        write_error(error_buffer, error_buffer_size, "Неизвестная ошибка расширения");
        return 3;
    }
}
