#include "ticker/config/settings.hpp"

#include <simdjson.h>

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <filesystem>

namespace ticker {

namespace {

namespace fs = std::filesystem;

std::string parent_dir(const std::string& path) {
    const fs::path p(path);
    if (p.has_parent_path()) {
        return p.parent_path().string();
    }
    return ".";
}

std::string resolve_relative_to(const std::string& base_dir, const std::string& path) {
    const fs::path p(path);
    if (p.is_absolute()) {
        return path;
    }
    return (fs::path(base_dir) / p).lexically_normal().string();
}

std::string join_path(const std::string& dir, const std::string& file) {
    if (dir.empty()) {
        return file;
    }
    if (dir.back() == '/') {
        return dir + file;
    }
    return dir + '/' + file;
}

std::vector<std::string> read_string_array(simdjson::ondemand::value& val) {
    std::vector<std::string> out;
    for (auto elem : val.get_array()) {
        std::string_view sv;
        if (elem.get(sv) != simdjson::SUCCESS) {
            throw std::invalid_argument("config array element must be a string");
        }
        out.emplace_back(sv);
    }
    return out;
}

std::vector<std::int64_t> read_int64_array(simdjson::ondemand::value& val) {
    std::vector<std::int64_t> out;
    for (auto elem : val.get_array()) {
        std::int64_t n = 0;
        if (elem.get(n) != simdjson::SUCCESS) {
            throw std::invalid_argument("config array element must be an integer");
        }
        out.push_back(n);
    }
    return out;
}

void apply_optional_string(simdjson::ondemand::object& obj,
                           const char* key,
                           std::string& target) {
    auto field = obj[key];
    if (field.error() == simdjson::SUCCESS) {
        std::string_view sv;
        if (field.get(sv) == simdjson::SUCCESS && !sv.empty()) {
            target.assign(sv);
        }
    }
}

void apply_optional_string_or_null(simdjson::ondemand::object& obj,
                                   const char* key,
                                   std::optional<std::string>& target) {
    auto field = obj[key];
    if (field.error() != simdjson::SUCCESS) {
        return;
    }
    if (field.type() == simdjson::ondemand::json_type::null) {
        target.reset();
        return;
    }
    std::string_view sv;
    if (field.get(sv) == simdjson::SUCCESS) {
        if (sv.empty()) {
            target.reset();
        } else {
            target = std::string(sv);
        }
    }
}

} // namespace

std::string Settings::output_csv_path() const {
    return join_path(output_dir, output_file);
}

std::vector<std::int64_t> Settings::window_durations_ns() const {
    std::vector<std::int64_t> out;
    out.reserve(window_durations_secs.size());
    for (std::int64_t secs : window_durations_secs) {
        out.push_back(secs * 1'000'000'000LL);
    }
    return out;
}

Settings Settings::from_json_file(const std::string& path) {
    const std::string config_dir = parent_dir(path);

    simdjson::ondemand::parser parser;
    simdjson::padded_string json;
    try {
        json = simdjson::padded_string::load(path);
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("failed to read config file: ") + path + ": " + e.what());
    }

    Settings cfg;
    try {
        simdjson::ondemand::document doc = parser.iterate(json);
        simdjson::ondemand::object obj = doc.get_object();

        auto symbols_field = obj["symbols"];
        if (!symbols_field.error()) {
            simdjson::ondemand::value symbols_val = symbols_field.value();
            cfg.symbols = read_string_array(symbols_val);
        }

        auto windows_field = obj["window_durations_secs"];
        if (!windows_field.error()) {
            simdjson::ondemand::value windows_val = windows_field.value();
            cfg.window_durations_secs = read_int64_array(windows_val);
        }

        apply_optional_string(obj, "output_dir", cfg.output_dir);
        apply_optional_string(obj, "output_file", cfg.output_file);
        apply_optional_string(obj, "ws_host", cfg.ws_host);
        apply_optional_string(obj, "ws_port", cfg.ws_port);
        apply_optional_string_or_null(obj, "replay_path", cfg.replay_path);
    } catch (const simdjson::simdjson_error& e) {
        throw std::runtime_error(std::string("invalid config JSON in ") + path + ": " + e.what());
    }

    if (cfg.symbols.empty()) {
        throw std::invalid_argument("config must list at least one symbol");
    }
    if (cfg.window_durations_secs.empty()) {
        throw std::invalid_argument("config must list at least one window duration");
    }

    cfg.output_dir = resolve_relative_to(config_dir, cfg.output_dir);
    if (cfg.replay_path) {
        cfg.replay_path = resolve_relative_to(config_dir, *cfg.replay_path);
    }

    return cfg;
}

} // namespace ticker
