#pragma once

#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <memory>

/* Recent log lines, kept in memory so that the UI can show them. The rest of
 * the program just logs through spdlog and doesn't know about this. */
struct LogHistory {
    using Buffer = spdlog::sinks::ringbuffer_sink_mt;

    static constexpr std::size_t MESSAGE_LINES = 50;
    static constexpr std::size_t TRACE_LINES = 200;

    std::shared_ptr<Buffer> messages = std::make_shared<Buffer>(MESSAGE_LINES);
    std::shared_ptr<Buffer> traces = std::make_shared<Buffer>(TRACE_LINES);
};

// attach a new history to the default logger; call once, before anything that
// should be caught is logged
inline LogHistory install_log_history() {
    LogHistory history;
    auto& sinks = spdlog::default_logger()->sinks();

    spdlog::set_level(spdlog::level::trace);
    // the console only shows info and above
    sinks.front()->set_level(spdlog::level::info);

    history.messages->set_level(spdlog::level::info);
    sinks.push_back(history.messages);
    sinks.push_back(history.traces);
    return history;
}
