#include "plugin_api.h"

#include <dlfcn.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct LoadedPlugin {
    void* handle = nullptr;
    PluginApiVersionFunction api_version = nullptr;
    CalculateDiscountFunction calculate_discount = nullptr;
    fs::path cached_path;
};

struct FileFingerprint {
    fs::file_time_type modified_at;
    std::uintmax_t size;

    bool operator==(const FileFingerprint& other) const {
        return modified_at == other.modified_at && size == other.size;
    }
};

struct SafeDiscount {
    double amount = 0.0;
    std::string message = "Расширение недоступно — скидка не применена";
};

class PluginManager {
public:
    explicit PluginManager(fs::path plugin_path)
        : plugin_path_(fs::absolute(std::move(plugin_path))) {}

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    ~PluginManager() {
        unload(plugin_);
    }

    bool reload_if_changed(bool force = false) {
        const auto fingerprint = read_fingerprint();
        if (!fingerprint.has_value()) {
            if (!missing_reported_) {
                std::cerr << "Ошибка расширения: файл не найден: " << plugin_path_ << '\n';
                missing_reported_ = true;
            }
            return false;
        }

        missing_reported_ = false;
        if (!force && last_seen_.has_value() && fingerprint.value() == last_seen_.value()) {
            return false;
        }
        last_seen_ = fingerprint;

        try {
            LoadedPlugin candidate = load_candidate();
            unload(plugin_);
            plugin_ = std::move(candidate);
            std::cout << "Расширение загружено: " << plugin_path_ << '\n';
            return true;
        } catch (const std::exception& exception) {
            std::cerr << "Ошибка загрузки расширения: " << exception.what() << '\n';
            if (plugin_.handle != nullptr) {
                std::cerr << "Продолжаю использовать последнюю рабочую версию.\n";
            } else {
                std::cerr << "Работа продолжается без скидки.\n";
            }
            return false;
        }
    }

    SafeDiscount calculate(const std::vector<CartItem>& items, double subtotal) const {
        if (plugin_.calculate_discount == nullptr) {
            return {};
        }

        DiscountResult raw_result{0.0, nullptr};
        std::array<char, 512> error_buffer{};
        const int status = plugin_.calculate_discount(
            items.data(),
            items.size(),
            subtotal,
            &raw_result,
            error_buffer.data(),
            error_buffer.size());

        if (status != 0) {
            const std::string details = error_buffer[0] == '\0'
                ? "код ошибки " + std::to_string(status)
                : std::string(error_buffer.data());
            throw std::runtime_error(details);
        }
        if (!std::isfinite(raw_result.amount) || raw_result.amount < 0.0 || raw_result.amount > subtotal) {
            throw std::runtime_error("плагин вернул недопустимый размер скидки");
        }

        return {
            raw_result.amount,
            raw_result.message == nullptr ? "Скидка рассчитана расширением" : raw_result.message,
        };
    }

private:
    std::optional<FileFingerprint> read_fingerprint() const {
        std::error_code error;
        const auto modified_at = fs::last_write_time(plugin_path_, error);
        if (error) {
            return std::nullopt;
        }
        const auto size = fs::file_size(plugin_path_, error);
        if (error) {
            return std::nullopt;
        }
        return FileFingerprint{modified_at, size};
    }

    LoadedPlugin load_candidate() {
        const fs::path cache_directory = fs::temp_directory_path() / "rimmrs-extension-lab";
        fs::create_directories(cache_directory);

        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const fs::path cached_path = cache_directory /
            ("discount_" + std::to_string(::getpid()) + "_" + std::to_string(++reload_number_) + "_" +
             std::to_string(now) + plugin_path_.extension().string());

        fs::copy_file(plugin_path_, cached_path, fs::copy_options::overwrite_existing);

        LoadedPlugin candidate;
        candidate.cached_path = cached_path;
        candidate.handle = ::dlopen(cached_path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (candidate.handle == nullptr) {
            const char* raw_error = ::dlerror();
            const std::string details = raw_error == nullptr ? "неизвестная ошибка dlopen" : raw_error;
            remove_cached_file(cached_path);
            throw std::runtime_error(details);
        }

        try {
            candidate.api_version = load_symbol<PluginApiVersionFunction>(candidate.handle, "plugin_api_version");
            candidate.calculate_discount =
                load_symbol<CalculateDiscountFunction>(candidate.handle, "calculate_discount");

            const int version = candidate.api_version();
            if (version != kCartPluginApiVersion) {
                throw std::runtime_error(
                    "несовместимая версия API: " + std::to_string(version) +
                    ", ожидалась " + std::to_string(kCartPluginApiVersion));
            }
        } catch (...) {
            unload(candidate);
            throw;
        }

        return candidate;
    }

    template <typename Function>
    static Function load_symbol(void* handle, const char* name) {
        ::dlerror();
        void* raw_symbol = ::dlsym(handle, name);
        const char* error = ::dlerror();
        if (error != nullptr) {
            throw std::runtime_error("не найдена функция " + std::string(name) + ": " + error);
        }

        static_assert(sizeof(Function) == sizeof(raw_symbol));
        Function function = nullptr;
        std::memcpy(&function, &raw_symbol, sizeof(function));
        return function;
    }

    static void remove_cached_file(const fs::path& path) {
        if (path.empty()) {
            return;
        }
        std::error_code ignored;
        fs::remove(path, ignored);
    }

    static void unload(LoadedPlugin& plugin) {
        if (plugin.handle != nullptr) {
            ::dlclose(plugin.handle);
            plugin.handle = nullptr;
        }
        remove_cached_file(plugin.cached_path);
        plugin.cached_path.clear();
        plugin.api_version = nullptr;
        plugin.calculate_discount = nullptr;
    }

    fs::path plugin_path_;
    std::optional<FileFingerprint> last_seen_;
    LoadedPlugin plugin_;
    std::uint64_t reload_number_ = 0;
    bool missing_reported_ = false;
};

double subtotal_for(const std::vector<CartItem>& items) {
    double subtotal = 0.0;
    for (const auto& item : items) {
        subtotal += item.unit_price * item.quantity;
    }
    return subtotal;
}

void print_receipt(PluginManager& plugin, const std::vector<CartItem>& items) {
    plugin.reload_if_changed();

    const double subtotal = subtotal_for(items);
    SafeDiscount discount;
    try {
        discount = plugin.calculate(items, subtotal);
    } catch (const std::exception& exception) {
        std::cerr << "Ошибка при вызове расширения: " << exception.what() << '\n';
        std::cerr << "Работа продолжается без скидки.\n";
    }

    std::cout << "\nКорзина:\n";
    for (const auto& item : items) {
        std::cout << "  " << item.name << " × " << item.quantity << " = "
                  << std::fixed << std::setprecision(2) << item.unit_price * item.quantity << " руб.\n";
    }
    std::cout << "Подытог: " << subtotal << " руб.\n"
              << discount.message << '\n'
              << "Скидка: " << discount.amount << " руб.\n"
              << "Итого: " << subtotal - discount.amount << " руб.\n\n";
}

fs::path default_plugin_path(const char* executable) {
    const fs::path executable_path = fs::absolute(executable);
#if defined(__APPLE__)
    constexpr const char* plugin_name = "libdiscount_plugin.dylib";
#else
    constexpr const char* plugin_name = "libdiscount_plugin.so";
#endif
    return executable_path.parent_path() / "plugins" / plugin_name;
}

}  // namespace

int main(int argc, char* argv[]) {
    const fs::path plugin_path = argc >= 2 ? fs::path(argv[1]) : default_plugin_path(argv[0]);
    PluginManager plugin(plugin_path);

    const std::vector<CartItem> cart = {
        {"Кофе", 399.90, 2},
        {"Кружка", 699.00, 1},
        {"Стикеры", 99.90, 3},
    };

    std::cout << "Интернет-магазин с подключаемыми правилами скидок\n";
    plugin.reload_if_changed(true);
    print_receipt(plugin, cart);

    while (true) {
        std::cout << "Нажмите Enter для перерасчёта или введите q для выхода.\n" << std::flush;
        std::string command;
        if (!std::getline(std::cin, command) || command == "q" || command == "Q") {
            break;
        }
        print_receipt(plugin, cart);
    }

    return 0;
}
