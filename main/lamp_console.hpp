#pragma once

#include <expected>

// The lamp's fallback control surface, on the serial console.
//
// Matter is the real one. This exists for the bench, and for the day
// commissioning misbehaves and the lamp still has to be provably alive.
namespace LAMP_CONSOLE
{

    enum class CONSOLE_ERRORS
    {
        REGISTER_FAILED,
        REPL_START_FAILED,
    };

    // With Matter running the chip shell owns the console UART, so the commands
    // are registered there and reached as `matter esp lamp ...`. Without it the
    // lamp gets its own prompt and they are just `lamp ...`.
    std::expected<void, CONSOLE_ERRORS> start(bool matter_running);

    const char* error_to_string(CONSOLE_ERRORS err);

}  // namespace LAMP_CONSOLE
