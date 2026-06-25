#pragma once

#include <boost/asio/io_context.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ticker {

class WebSocketClient;

class FeedSource {
public:
    using MessageHandler = std::function<void(std::string_view)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    FeedSource(boost::asio::io_context& ioc,
                         std::string host,
                         std::string port);

    void start(const std::vector<std::string>& symbols,
               MessageHandler on_message,
               ErrorHandler on_error);

    void stop();

    static std::size_t replay_from_file(const std::string& path, MessageHandler on_message);

private:
    boost::asio::io_context& ioc_;
    std::string host_;
    std::string port_;
    std::shared_ptr<WebSocketClient> client_;
};

} // namespace ticker
