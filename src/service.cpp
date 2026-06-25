#include "ticker/service.hpp"

#include "ticker/feed/feed_source.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>

#include <iostream>
#include <utility>

namespace ticker {

Service::Service(Settings config, CsvWriter& logger)
    : config_(std::move(config)),
      logger_(logger),
      processor_(config_.symbols, config_.window_durations_ns(), logger_) {}

int Service::run() {
    if (config_.replay_path && !config_.replay_path->empty()) {
        return run_replay();
    }
    return run_live();
}

int Service::run_replay() {
    std::cerr << "Replay mode: reading " << *config_.replay_path << "\n";

    try {
        const std::size_t line_count = FeedSource::replay_from_file(
            *config_.replay_path, [this](std::string_view msg) { processor_.on_message(msg); });

        std::cerr << "Replay complete: " << line_count << " messages read, "
                  << parse_error_count() << " parse errors, " << dropped_log_count()
                  << " log records dropped.\n";
        std::cerr << "Output written to " << config_.output_csv_path() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}

int Service::run_live() {
    std::cerr << "Live mode: connecting to wss://" << config_.ws_host << ", symbols=";
    for (const auto& s : config_.symbols) {
        std::cerr << s << " ";
    }
    std::cerr << "\n";

    boost::asio::io_context ioc;
    FeedSource connection(ioc, config_.ws_host, config_.ws_port);

    boost::asio::signal_set signals(ioc, SIGINT, SIGTERM);
    signals.async_wait([&](const boost::system::error_code&, int) {
        std::cerr << "\nShutdown requested, closing connection...\n";
        connection.stop();
    });

    connection.start(
        config_.symbols,
        [this](std::string_view msg) { processor_.on_message(msg); },
        [&ioc](const std::string& err) {
            std::cerr << "WS error: " << err << "\n";
            ioc.stop();
        });

    ioc.run();

    std::cerr << "Stopped. Parse errors: " << parse_error_count()
              << ", dropped log records: " << dropped_log_count() << "\n";
    return 0;
}

} // namespace ticker
