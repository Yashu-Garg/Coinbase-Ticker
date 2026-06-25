#pragma once
// Parse Coinbase RFC3339 UTC → ns. Manual scan; avoids locale/strptime on hot path.
//
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <stdexcept>

namespace ticker {

// Days from the civil epoch (1970-01-01) to the given (proleptic Gregorian)
// date. This is Howard Hinnant's well-known constant-time civil_from_days
// inverse (days_from_civil); see http://howardhinnant.github.io/date_algorithms.html
inline std::int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);               // [0, 399]
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;       // [0, 365]
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;                // [0, 146096]
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

// Parses "YYYY-MM-DDTHH:MM:SS[.fraction]Z" into nanoseconds since the Unix
// epoch (UTC). Throws std::invalid_argument on a malformed string.
inline std::int64_t parse_time_ns(std::string_view s) {
    if (s.size() < 20 || s[4] != '-' || s[7] != '-' || s[10] != 'T' ||
        s[13] != ':' || s[16] != ':') {
        throw std::invalid_argument("malformed RFC3339 timestamp");
    }

    auto digit2 = [&](std::size_t pos) -> int {
        return (s[pos] - '0') * 10 + (s[pos + 1] - '0');
    };
    auto digit4 = [&](std::size_t pos) -> int {
        return (s[pos] - '0') * 1000 + (s[pos + 1] - '0') * 100 +
               (s[pos + 2] - '0') * 10 + (s[pos + 3] - '0');
    };

    const int year   = digit4(0);
    const int month  = digit2(5);
    const int day    = digit2(8);
    const int hour   = digit2(11);
    const int minute = digit2(14);
    const int second = digit2(17);

    std::size_t i = 19;
    std::int64_t nanos_of_second = 0;
    if (i < s.size() && s[i] == '.') {
        ++i;
        int frac_digits = 0;
        std::int64_t frac = 0;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
            if (frac_digits < 9) {
                frac = frac * 10 + (s[i] - '0');
                ++frac_digits;
            }
            ++i;
        }
        static constexpr std::int64_t kPow10[10] = {
            1, 10, 100, 1'000, 10'000, 100'000,
            1'000'000, 10'000'000, 100'000'000, 1'000'000'000
        };
        nanos_of_second = frac * kPow10[9 - frac_digits];
    }

    if (i >= s.size() || s[i] != 'Z') {
        throw std::invalid_argument("timestamp missing UTC 'Z' suffix");
    }

    const std::int64_t days = days_from_civil(year, static_cast<unsigned>(month),
                                               static_cast<unsigned>(day));
    const std::int64_t seconds_of_day =
        hour * 3600LL + minute * 60LL + second;

    return (days * 86400LL + seconds_of_day) * 1'000'000'000LL + nanos_of_second;
}

// Inverse of days_from_civil -- Howard Hinnant's civil_from_days. Given a
// day count since the Unix epoch, returns the (proleptic Gregorian) civil
// date. Only used by format_time_ns below, i.e. only on the
// logger thread when rendering a CSV row -- never on the hot path.
struct CivilDate { int y; unsigned m; unsigned d; };

inline CivilDate civil_from_days(std::int64_t z) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);              // [0, 146096]
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; // [0, 399]
    const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);              // [0, 365]
    const unsigned mp = (5 * doy + 2) / 153;                                   // [0, 11]
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;                           // [1, 31]
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;                              // [1, 12]
    return CivilDate{static_cast<int>(y + (m <= 2 ? 1 : 0)), m, d};
}

// Formats nanoseconds-since-epoch back into the same RFC3339 shape Coinbase
// sends ("YYYY-MM-DDTHH:MM:SS.ffffffZ"), at microsecond resolution, for the
// CSV "time" column -- this is purely a display step on the logger thread.
inline std::string format_time_ns(std::int64_t ns) {
    std::int64_t total_seconds = ns / 1'000'000'000LL;
    std::int64_t nanos = ns % 1'000'000'000LL;
    if (nanos < 0) { nanos += 1'000'000'000LL; total_seconds -= 1; }

    std::int64_t days = total_seconds / 86400;
    std::int64_t sec_of_day = total_seconds % 86400;
    if (sec_of_day < 0) { sec_of_day += 86400; days -= 1; }

    const CivilDate cd = civil_from_days(days);
    const int hour = static_cast<int>(sec_of_day / 3600);
    const int minute = static_cast<int>((sec_of_day % 3600) / 60);
    const int second = static_cast<int>(sec_of_day % 60);
    const int micros = static_cast<int>(nanos / 1000);

    char buf[40];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02d:%02d:%02d.%06dZ",
                  cd.y, cd.m, cd.d, hour, minute, second, micros);
    return std::string(buf);
}

} // namespace ticker
