#pragma once
// Price as int64 micro-dollars. Exact mean/range; strtod only avoided on ingest.
//
#include <cstdint>
#include <string_view>
#include <stdexcept>
#include <cmath>

namespace ticker {

inline constexpr std::int64_t kPriceScale = 1'000'000; // 6 fractional digits

// Parses a decimal price string (e.g. "21932.98", "143.0501") into an
// integer number of micro-dollars. Throws std::invalid_argument on a
// malformed string -- callers should treat that as a parse failure for the
// enclosing ticker message, not crash the process.
inline std::int64_t parse_price_to_micros(std::string_view s) {
    if (s.empty()) {
        throw std::invalid_argument("empty price string");
    }

    std::size_t i = 0;
    bool negative = false;
    if (s[i] == '-') { negative = true; ++i; }

    std::int64_t int_part = 0;
    bool saw_digit = false;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
        int_part = int_part * 10 + (s[i] - '0');
        saw_digit = true;
    }

    std::int64_t frac_part = 0;
    int frac_digits = 0;
    bool round_up = false;

    if (i < s.size() && s[i] == '.') {
        ++i;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
            saw_digit = true;
            if (frac_digits < 6) {
                frac_part = frac_part * 10 + (s[i] - '0');
                ++frac_digits;
            } else if (frac_digits == 6) {
                // First digit beyond our precision: use it only to decide
                // rounding of the last kept digit.
                round_up = (s[i] - '0') >= 5;
                ++frac_digits; // stop counting further digits
            }
        }
    }

    if (!saw_digit || i != s.size()) {
        throw std::invalid_argument("malformed price string");
    }

    // Scale the fractional part up to 6 digits.
    static constexpr std::int64_t kPow10[7] = {
        1, 10, 100, 1'000, 10'000, 100'000, 1'000'000
    };
    int kept_frac_digits = frac_digits > 6 ? 6 : frac_digits;
    frac_part *= kPow10[6 - kept_frac_digits];
    if (round_up) {
        frac_part += 1;
    }

    std::int64_t micros = int_part * kPriceScale + frac_part;
    return negative ? -micros : micros;
}

// Only used when formatting a value for the CSV column or for diagnostics --
// never on the per-event hot path.
inline double micros_to_double(std::int64_t micros) {
    return static_cast<double>(micros) / static_cast<double>(kPriceScale);
}

} // namespace ticker
