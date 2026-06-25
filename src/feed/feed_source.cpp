#include "ticker/feed/feed_source.hpp"
#include "ticker/feed/websocket_client.hpp"

#include <fstream>
#include <iostream>
#include <utility>

namespace ticker {

FeedSource::FeedSource(boost::asio::io_context& ioc,
                                           std::string host,
                                           std::string port)
    : ioc_(ioc), host_(std::move(host)), port_(std::move(port)) {}

void FeedSource::start(const std::vector<std::string>& symbols,
                                 MessageHandler on_message,
                                 ErrorHandler on_error) {
    client_ = WebSocketClient::create(ioc_, host_, port_);
    client_->run(symbols, std::move(on_message), std::move(on_error));
}

void FeedSource::stop() {
    if (client_) {
        client_->stop();
    }
}

std::size_t FeedSource::replay_from_file(const std::string& path,
                                                   MessageHandler on_message) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("failed to open replay file: " + path);
    }

    std::string line;
    std::size_t line_count = 0;
    while (std::getline(in, line)) {
        if (line.empty()) {
            continue;
        }
        on_message(line);
        ++line_count;
    }
    return line_count;
}

} // namespace ticker
