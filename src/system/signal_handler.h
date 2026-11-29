/*!
    \file       signal_handler.h
    \brief      Cross-platform SIGINT/SIGTERM/Console graceful shutdown coordinator
    \author     seadog.ahn@gmail.com
    \date       2026
*/

#ifndef CORAL_SYSTEM_SIGNAL_HANDLER_H
#define CORAL_SYSTEM_SIGNAL_HANDLER_H

#include "platform.h"

#include <functional>

namespace coral {

class CORAL_API signal_handler {
public:
    //! Install OS handlers for SIGINT / SIGTERM (POSIX) or Console Ctrl-C/Close (Windows)
    static void install();

    //! Register a cleanup hook invoked once when shutdown is triggered
    static void on_shutdown(std::function<void()> callback);

    static bool is_shutdown_requested() noexcept;
    static void request_shutdown() noexcept;

    //! Block calling thread until OS signal or request_shutdown() occurs
    static void wait_for_shutdown();

    //! Reset shutdown state (useful in tests)
    static void reset() noexcept;
};

} // namespace coral

#endif // CORAL_SYSTEM_SIGNAL_HANDLER_H
