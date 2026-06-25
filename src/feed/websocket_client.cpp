#include "ticker/feed/websocket_client.hpp"
#include <boost/asio/strand.hpp>
#include <boost/asio/ssl/verify_mode.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <chrono>

namespace ticker {

WebSocketClient::WebSocketClient(net::io_context& ioc, std::string host, std::string port)
    : ioc_(ioc)
    , ssl_ctx_(ssl::context::tlsv12_client)
    , resolver_(net::make_strand(ioc))
    , ws_(net::make_strand(ioc), ssl_ctx_)
    , host_(std::move(host))
    , port_(std::move(port)) {
    ssl_ctx_.set_default_verify_paths();
    ssl_ctx_.set_verify_mode(ssl::verify_peer);
    ws_.next_layer().set_verify_callback(ssl::host_name_verification(host_));
}

void WebSocketClient::run(std::vector<std::string> product_ids,
                            MessageHandler on_message,
                            ErrorHandler on_error) {
    product_ids_ = std::move(product_ids);
    on_message_ = std::move(on_message);
    on_error_ = std::move(on_error);

    std::string ids_json;
    for (std::size_t i = 0; i < product_ids_.size(); ++i) {
        if (i) ids_json += ',';
        ids_json += '"' + product_ids_[i] + '"';
    }
    // A single subscribe message, one connection, covering every symbol --
    // see docs/architecture.md "multi-symbol design".
    subscribe_payload_ =
        R"({"type":"subscribe","channels":[{"name":"ticker","product_ids":[)" +
        ids_json + R"(]}]})";

    resolver_.async_resolve(host_, port_,
        beast::bind_front_handler(&WebSocketClient::on_resolve, shared_from_this()));
}

void WebSocketClient::stop() {
    net::post(ws_.get_executor(), [self = shared_from_this()] {
        if (beast::get_lowest_layer(self->ws_).socket().is_open()) {
            self->ws_.async_close(websocket::close_code::normal,
                [](beast::error_code) { /* shutdown path: nothing useful to do with this */ });
        }
    });
}

void WebSocketClient::on_resolve(beast::error_code ec, tcp::resolver::results_type results) {
    if (ec) return fail(ec, "resolve");
    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));
    beast::get_lowest_layer(ws_).async_connect(
        results, beast::bind_front_handler(&WebSocketClient::on_connect, shared_from_this()));
}

void WebSocketClient::on_connect(beast::error_code ec,
                                   tcp::resolver::results_type::endpoint_type) {
    if (ec) return fail(ec, "connect");

    // Disable Nagle's algorithm. Coinbase ticker messages arrive one at a
    // time and we read+react to each individually -- batching small writes
    // for round-trip efficiency (Nagle's actual purpose) is the wrong
    // tradeoff for a feed where per-message latency is what matters. See
    // docs/architecture.md section 1.
    beast::get_lowest_layer(ws_).socket().set_option(tcp::no_delay(true));

    if (!SSL_set_tlsext_host_name(ws_.next_layer().native_handle(), host_.c_str())) {
        beast::error_code ssl_ec{static_cast<int>(::ERR_get_error()),
                                  net::error::get_ssl_category()};
        return fail(ssl_ec, "SNI set_tlsext_host_name");
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));
    ws_.next_layer().async_handshake(
        ssl::stream_base::client,
        beast::bind_front_handler(&WebSocketClient::on_ssl_handshake, shared_from_this()));
}

void WebSocketClient::on_ssl_handshake(beast::error_code ec) {
    if (ec) return fail(ec, "ssl_handshake");
    beast::get_lowest_layer(ws_).expires_never();
    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::client));
    ws_.async_handshake(host_, "/",
        beast::bind_front_handler(&WebSocketClient::on_handshake, shared_from_this()));
}

void WebSocketClient::on_handshake(beast::error_code ec) {
    if (ec) return fail(ec, "ws_handshake");
    ws_.async_write(net::buffer(subscribe_payload_),
        beast::bind_front_handler(&WebSocketClient::on_subscribe_written, shared_from_this()));
}

void WebSocketClient::on_subscribe_written(beast::error_code ec, std::size_t) {
    if (ec) return fail(ec, "write_subscribe");
    do_read();
}

void WebSocketClient::do_read() {
    ws_.async_read(buffer_,
        beast::bind_front_handler(&WebSocketClient::on_read, shared_from_this()));
}

void WebSocketClient::on_read(beast::error_code ec, std::size_t) {
    if (ec) {
        if (ec != websocket::error::closed) {
            fail(ec, "read");
        }
        return;
    }

    std::string_view msg(static_cast<const char*>(buffer_.data().data()), buffer_.size());
    on_message_(msg);
    buffer_.consume(buffer_.size());
    do_read();
}

void WebSocketClient::fail(beast::error_code ec, const char* what) {
    if (on_error_) {
        on_error_(std::string(what) + ": " + ec.message());
    }
}

} // namespace ticker
