#include "ticker/service.hpp"
#include "ticker/config/settings.hpp"
#include "ticker/logging/csv_writer.hpp"

#include <iostream>
#include <string>

namespace {

std::string config_path_from_args(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind("--config=", 0) == 0) {
            return arg.substr(std::string("--config=").size());
        }
        if (arg == "--config" && i + 1 < argc) {
            return argv[i + 1];
        }
    }
    if (argc >= 2 && argv[1][0] != '-') {
        return argv[1];
    }
    return "config.json";
}

void print_config_summary(const ticker::Settings& config) {
    std::cerr << "Config: symbols=[";
    for (std::size_t i = 0; i < config.symbols.size(); ++i) {
        if (i > 0) {
            std::cerr << ',';
        }
        std::cerr << config.symbols[i];
    }
    std::cerr << "] windows=[";
    for (std::size_t i = 0; i < config.window_durations_secs.size(); ++i) {
        if (i > 0) {
            std::cerr << ',';
        }
        std::cerr << config.window_durations_secs[i];
    }
    std::cerr << "]s output=" << config.output_csv_path() << " mode=";
    if (config.replay_path && !config.replay_path->empty()) {
        std::cerr << "replay\n";
    } else {
        std::cerr << "live\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::string config_path = config_path_from_args(argc, argv);

    ticker::Settings config;
    try {
        config = ticker::Settings::from_json_file(config_path);
    } catch (const std::exception& e) {
        std::cerr << "Config error: " << e.what() << "\n";
        std::cerr << "Usage: ticker [--config=path/to/config.json]\n";
        return 1;
    }

    print_config_summary(config);

    ticker::CsvWriter logger(config.output_csv_path());
    ticker::Service app(std::move(config), logger);
    return app.run();
}
