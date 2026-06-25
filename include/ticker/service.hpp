#pragma once

#include "ticker/pipeline/processor.hpp"
#include "ticker/config/settings.hpp"
#include "ticker/logging/csv_writer.hpp"

#include <cstdint>

namespace ticker {

class Service {
public:
    Service(Settings config, CsvWriter& logger);

    int run();

    std::uint64_t dropped_log_count() const { return logger_.dropped_count(); }
    std::uint64_t parse_error_count() const { return processor_.parse_error_count(); }

private:
    int run_replay();
    int run_live();

    Settings config_;
    CsvWriter& logger_;
    Processor processor_;
};

} // namespace ticker
