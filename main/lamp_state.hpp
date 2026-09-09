#pragma once

#include "led_driver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// The lamp's one source of truth: on/off, brightness, colour, and the three
// channels' own on/off and trim.
//
// Channels are a, b and c, the driver's three outputs. Which emitter each one
// lights is the driver's business, set from Kconfig.
//
// Matter's attribute store is a mirror of this, never the other way round. Two
// sources of truth is how the Home app and the lamp end up disagreeing about
// whether the light is on.
//
// Every setter renders immediately, so the state and the light cannot drift.
// Rendering is three PWM duty writes, so it is cheap enough to do inline from a
// Matter callback or a console command.
namespace LAMP_STATE
{

    constexpr size_t CHANNEL_COUNT = LED_DRIVER::CHANNEL_COUNT;

    struct Snapshot
    {
        bool on;

        // Perceived brightness, 0..255. Kept while the lamp is off, so turning
        // it back on returns to the same setting.
        uint8_t brightness;

        // 0xRRGGBB in sRGB, normalised to full brightness. Intensity lives in
        // brightness, not in the colour.
        uint32_t rgb;

        // Per channel switch and trim, multiplying the colour. This is how one
        // emitter gets turned down or switched off on its own.
        std::array<bool, CHANNEL_COUNT> channel_on;
        std::array<uint8_t, CHANNEL_COUNT> channel_level;
    };

    // What a factory fresh lamp comes up as, and the values the Matter endpoints
    // are created with, so a first boot and a restored boot agree.
    //
    // On at half brightness in white, every channel full: bright enough to prove
    // the wiring, dim enough not to run untested hardware at full current on its
    // first power-up.
    constexpr bool DEFAULT_ON               = true;
    constexpr uint8_t DEFAULT_BRIGHTNESS    = 128;
    constexpr uint32_t DEFAULT_RGB          = 0xFFFFFF;
    constexpr bool DEFAULT_CHANNEL_ON       = true;
    constexpr uint8_t DEFAULT_CHANNEL_LEVEL = 255;

    void set_on(bool on);
    void set_brightness(uint8_t brightness);
    void set_rgb(uint32_t rgb);
    void set_channel_on(LED_DRIVER::Channel channel, bool on);
    void set_channel_level(LED_DRIVER::Channel channel, uint8_t level);
    void set(const Snapshot& state);

    Snapshot get();

    // Renders the current state without changing it. Called once at boot, after
    // anything that might restore an older state has had its say, so a lamp that
    // was left off does not flash white on every power-up.
    void apply();

    const char* channel_name(LED_DRIVER::Channel channel);

}  // namespace LAMP_STATE
