#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>

// Drives three PWM channels into one PT4115 constant current LED driver each.
//
// The point of this component is that duty is not brightness. The eye responds
// to light roughly as a cube root, so half duty looks about three quarters as
// bright. Callers work in perceived units and this translates.
//
// Brightness uses CIE L*, which is the definition of perceived lightness.
// Colour arrives as sRGB and is linearised with the sRGB transfer function.
// The two are multiplied in linear light space.
//
// The three outputs are called A, B and C, not red, green and blue. Which
// emitter hangs off which output is a wiring fact nobody knows until the lamp
// is lit, so it arrives in Config as a map and everything above this component
// stays colour blind.
//
// Knows nothing about Matter, NVS, or lamps. Give it a colour and a brightness.
namespace LED_DRIVER
{

    constexpr size_t CHANNEL_COUNT = 3;

    // The three PWM outputs, in the order their pins are configured.
    enum class Channel
    {
        A,
        B,
        C,
    };

    enum class LED_ERRORS
    {
        TIMER_CONFIG_FAILED,
        CHANNEL_CONFIG_FAILED,
    };

    struct Config
    {
        // Pin per output, indexed by Channel.
        std::array<int, CHANNEL_COUNT> gpio;

        // Output carrying the red, the green and the blue emitter, in that
        // order. Must be a permutation. Anything else is a config mistake, and
        // init falls back to A, B, C after logging it.
        std::array<Channel, CHANNEL_COUNT> colour_channels;

        // 100 Hz to 4882 Hz. The upper bound is the 14 bit resolution against the
        // 80 MHz APB clock. Low is better with a PT4115: its dimming ratio is
        // 5000:1 at 100 Hz but only 25:1 at 20 kHz.
        uint32_t pwm_freq_hz;

        // True for a driver that turns on with a low input. A PT4115 driven
        // straight off a GPIO is active high.
        bool active_low;
    };

    // Configures the LEDC timer and all three channels, and builds the curve
    // lookup tables. Leaves every channel dark.
    std::expected<void, LED_ERRORS> init(const Config& cfg);

    // Colour in sRGB, 0..255 per component. Sets the mix only. Overall output is
    // scaled by set_brightness, so (255, 0, 0) at brightness 128 is a red at half
    // perceived brightness, not a dim red at full.
    //
    // Each component lands on whichever output the colour map names, so a lamp
    // wired green first still goes red when asked for red.
    void set_rgb(uint8_t red, uint8_t green, uint8_t blue);

    // Perceived brightness, 0..255. 128 looks half as bright as 255, which is what
    // a person means when they say 50%. The duty behind it is about 18%.
    void set_brightness(uint8_t level);

    // Per channel trim, 0..255, on the same perceived scale as set_brightness and
    // starting at 255. It multiplies the colour, so it is how one emitter gets
    // turned down or switched off without touching the colour or the overall
    // brightness. The per channel calibration the real emitters will need is a
    // separate factor that multiplies on top of this one.
    void set_channel_gain(Channel channel, uint8_t level);

    // Duty actually being driven, 0..16383, for logging and bench work.
    uint32_t channel_duty(Channel channel);

    // "a", "b" or "c".
    const char* channel_name(Channel channel);

    const char* error_to_string(LED_ERRORS err);

}  // namespace LED_DRIVER
