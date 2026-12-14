#pragma once

#include <cstddef>

// Версия контракта между основной программой и плагином.
inline constexpr int kCartPluginApiVersion = 1;

struct CartItem {
    const char* name;
    double unit_price;
    int quantity;
};

struct DiscountResult {
    double amount;
    const char* message;
};

using PluginApiVersionFunction = int (*)();
using CalculateDiscountFunction = int (*)(
    const CartItem* items,
    std::size_t item_count,
    double subtotal,
    DiscountResult* result,
    char* error_buffer,
    std::size_t error_buffer_size);

extern "C" {

int plugin_api_version();

// Возвращает 0 при успехе. При ошибке возвращает ненулевой код и пишет
// понятное сообщение в error_buffer. Строка result->message должна жить
// как минимум до следующего вызова функции.
int calculate_discount(
    const CartItem* items,
    std::size_t item_count,
    double subtotal,
    DiscountResult* result,
    char* error_buffer,
    std::size_t error_buffer_size);

}  // extern "C"
