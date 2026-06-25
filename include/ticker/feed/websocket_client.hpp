#pragma once
// TLS WebSocket client; one connection, all symbols. Callbacks on io_context thread.
//
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/strand.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ticker {

namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;

class WebSocketClient : public std::enable_shared_from_this<WebSocketClient> {
public:
    using MessageHandler = std::function<void(std::string_view)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    static std::shared_ptr<WebSocketClient> create(net::io_context& ioc,
                                                      std::string host,
                                                      std::string port) {
        return std::shared_ptr<WebSocketClient>(
            new WebSocketClient(ioc, std::move(host), std::move(port)));
    }

    // Begins async connect -> TLS handshake -> WS handshake -> subscribe ->
    // read loop. Returns immediately; everything happens via the
    // io_context this client was constructed with.
    void run(std::vector<std::string> product_ids,
             MessageHandler on_message,
             ErrorHandler on_error);

    // Initiates an async close of the WebSocket connection. Safe to call
    // from outside the I/O thread (e.g. a signal handler posting onto the
    // io_context) as long as it's posted onto the same io_context as run().
    void stop();

private:
    WebSocketClient(net::io_context& ioc, std::string host, std::string port);

    void on_resolve(beast::error_code ec, tcp::resolver::results_type results);
    void on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type ep);
    void on_ssl_handshake(beast::error_code ec);
    void on_handshake(beast::error_code ec);
    void on_subscribe_written(beast::error_code ec, std::size_t bytes_transferred);
    void do_read();
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void fail(beast::error_code ec, const char* what);

    net::io_context& ioc_;
    ssl::context ssl_ctx_;
    tcp::resolver resolver_;
    websocket::stream<ssl::stream<beast::tcp_stream>> ws_;
    beast::flat_buffer buffer_;

    std::string host_;
    std::string port_;
    std::vector<std::string> product_ids_;
    std::string subscribe_payload_;

    MessageHandler on_message_;
    ErrorHandler on_error_;
};

} // namespace ticker
