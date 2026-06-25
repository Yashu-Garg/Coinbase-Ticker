#pragma once
// simdjson on-demand: type, product_id, price, time, trade_id only.
//
#include "ticker/types/price.hpp"
#include "ticker/types/tick.hpp"
#include "ticker/types/time.hpp"
#include <simdjson.h>
#include <string>
#include <optional>

namespace ticker {

struct ParsedTick {
    std::string product_id;
    Tick tick;
};

// Returns nullopt for non-ticker messages. Throws on malformed JSON or bad field shape;
// callers should catch and skip rather than tear down the feed.
inline std::optional<ParsedTick> parse_message(simdjson::ondemand::document& doc) {
    std::string_view type;
    if (doc["type"].get(type) != simdjson::SUCCESS || type != "ticker") {
        return std::nullopt;
    }

    ParsedTick ev;

    std::string_view product_id_sv;
    if (doc["product_id"].get(product_id_sv) != simdjson::SUCCESS) {
        throw std::invalid_argument("ticker message missing product_id");
    }
    ev.product_id.assign(product_id_sv);

    std::string_view price_sv;
    if (doc["price"].get(price_sv) != simdjson::SUCCESS) {
        throw std::invalid_argument("ticker message missing price");
    }
    ev.tick.price_micros = parse_price_to_micros(price_sv);

    std::string_view time_sv;
    if (doc["time"].get(time_sv) != simdjson::SUCCESS) {
        throw std::invalid_argument("ticker message missing time");
    }
    ev.tick.timestamp_ns = parse_time_ns(time_sv);

    std::int64_t trade_id = 0;
    if (doc["trade_id"].get(trade_id) != simdjson::SUCCESS) {
        throw std::invalid_argument("ticker message missing trade_id");
    }
    ev.tick.trade_id = trade_id;

    return ev;
}

} // namespace ticker
