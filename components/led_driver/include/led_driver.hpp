#pragma once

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
// Knows nothing about Matter, NVS, or lamps. Give it a colour and a brightness.
namespace LED_DRIVER
{

    enum class Channel
    {
        RED,
        GREEN,
        BLUE,
    };

    enum class LED_ERRORS
    {
        TIMER_CONFIG_FAILED,
        CHANNEL_CONFIG_FAILED,
    };

    struct Config
    {
        int gpio_red;
        int gpio_green;
        int gpio_blue;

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

    // Colour in sRGB, 0..255 per channel. Sets the mix only. Overall output is
    // scaled by set_brightness, so (255, 0, 0) at brightness 128 is a red at half
    // perceived brightness, not a dim red at full.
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

    const char* error_to_string(LED_ERRORS err);

}  // namespace LED_DRIVER
