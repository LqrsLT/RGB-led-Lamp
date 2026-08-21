#pragma once

#include <expected>

// The lamp on Matter: one Extended Color Light endpoint, commissioned from the
// Google Home app.
//
// Matter drives the lamp by writing attributes, which land in LAMP_STATE and get
// rendered from there. Nothing else in the firmware talks to the CHIP stack.
namespace MATTER_HANDLER
{

    enum class MATTER_ERRORS
    {
        NODE_CREATE_FAILED,
        ENDPOINT_CREATE_FAILED,
        START_FAILED,
    };

    // Builds the endpoint, starts the stack and restores the last state from the
    // attribute store. After this the lamp is commissionable, or already on a
    // fabric if it has been commissioned before.
    std::expected<void, MATTER_ERRORS> start();

    // Mirrors LAMP_STATE into the attribute store, so a change made over the
    // serial console shows up in the Home app. Does nothing before start().
    void report_state();

    const char* error_to_string(MATTER_ERRORS err);

}  // namespace MATTER_HANDLER
