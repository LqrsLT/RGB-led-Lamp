#include "led_driver.hpp"

#include <esp_err.h>
#include <esp_log.h>

#include <array>
#include <cmath>
#include <driver/ledc.h>

static const char* TAG = "LedDriver";

namespace LED_DRIVER
{

    namespace
    {

        // 14 bits is the ESP32-S3's LEDC ceiling, and the low end of the perceptual
        // curve needs it: L* of 1 is 0.11% duty, which is 18 counts here but only 9 at
        // 13 bits. It also caps the PWM frequency at 80 MHz / 16384 = 4882 Hz, which
        // costs nothing because the PT4115 wants a few hundred Hz anyway.
        constexpr ledc_timer_bit_t PWM_RESOLUTION = LEDC_TIMER_14_BIT;
        constexpr uint32_t PWM_MAX_DUTY           = (1u << 14) - 1u;
        constexpr ledc_mode_t PWM_MODE            = LEDC_LOW_SPEED_MODE;
        constexpr ledc_timer_t PWM_TIMER          = LEDC_TIMER_0;

        constexpr std::array<ledc_channel_t, CHANNEL_COUNT> LEDC_CHANNELS = {
            LEDC_CHANNEL_0,
            LEDC_CHANNEL_1,
            LEDC_CHANNEL_2,
        };

        constexpr std::array<const char*, CHANNEL_COUNT> CHANNEL_NAMES = {"a", "b", "c"};

        // Which output each sRGB component drives, red first. Identity until
        // init is told otherwise.
        std::array<size_t, CHANNEL_COUNT> _colour_channel = {0, 1, 2};

        bool _active_low                                = false;
        bool _ready                                     = false;
        float _luminance                                = 1.0f;  // from the brightness curve, 0..1
        std::array<float, CHANNEL_COUNT> _colour_linear = {1.0f, 1.0f, 1.0f};
        std::array<float, CHANNEL_COUNT> _gain          = {1.0f, 1.0f, 1.0f};
        std::array<uint32_t, CHANNEL_COUNT> _duty       = {0, 0, 0};

        // Perceived level 0..255 to relative luminance 0..1, and sRGB 0..255 to linear
        // 0..1. Built once at init because powf is not usable in a constant expression.
        std::array<float, 256> _level_to_luminance = {};
        std::array<float, 256> _srgb_to_linear     = {};

        // CIE L* inverse. L* is perceived lightness on 0..100, Y is relative luminance.
        // Below L* of 8 the standard uses a linear segment so the curve does not go
        // vertical at black.
        float cie_luminance(float lstar)
        {
            if (lstar <= 8.0f)
            {
                return lstar / 903.3f;
            }
            const float f = (lstar + 16.0f) / 116.0f;
            return f * f * f;
        }

        // sRGB transfer function, decoding a display value to linear light.
        float srgb_linear(float value)
        {
            if (value <= 0.04045f)
            {
                return value / 12.92f;
            }
            return powf((value + 0.055f) / 1.055f, 2.4f);
        }

        void build_tables()
        {
            for (size_t i = 0; i < _level_to_luminance.size(); ++i)
            {
                const float lstar      = (static_cast<float>(i) / 255.0f) * 100.0f;
                _level_to_luminance[i] = cie_luminance(lstar);
                _srgb_to_linear[i]     = srgb_linear(static_cast<float>(i) / 255.0f);
            }
        }

        // Three distinct outputs, one each. Anything else would leave an output
        // permanently dark and double up another.
        bool is_permutation(const std::array<Channel, CHANNEL_COUNT>& map)
        {
            std::array<bool, CHANNEL_COUNT> seen = {};
            for (const Channel channel : map)
            {
                const auto index = static_cast<size_t>(channel);
                if (index >= CHANNEL_COUNT || seen[index])
                {
                    return false;
                }
                seen[index] = true;
            }
            return true;
        }

        // A PT4115 with a floating DIM pin sits at full brightness, so an inverting
        // driver needs the duty flipped on the way to the hardware.
        uint32_t to_hardware_duty(uint32_t duty)
        {
            return _active_low ? PWM_MAX_DUTY - duty : duty;
        }

        void write_channels()
        {
            if (!_ready)
            {
                return;
            }

            for (size_t i = 0; i < CHANNEL_COUNT; ++i)
            {
                const float light   = _luminance * _colour_linear[i] * _gain[i];
                const uint32_t duty = static_cast<uint32_t>(light * PWM_MAX_DUTY + 0.5f);

                _duty[i] = duty > PWM_MAX_DUTY ? PWM_MAX_DUTY : duty;
                ledc_set_duty(PWM_MODE, LEDC_CHANNELS[i], to_hardware_duty(_duty[i]));
                ledc_update_duty(PWM_MODE, LEDC_CHANNELS[i]);
            }
        }

    }  // namespace

    std::expected<void, LED_ERRORS> init(const Config& cfg)
    {
        build_tables();
        _active_low = cfg.active_low;

        if (is_permutation(cfg.colour_channels))
        {
            for (size_t i = 0; i < CHANNEL_COUNT; ++i)
            {
                _colour_channel[i] = static_cast<size_t>(cfg.colour_channels[i]);
            }
        }
        else
        {
            ESP_LOGW(TAG, "colour map is not a permutation, using a, b, c in order");
            _colour_channel = {0, 1, 2};
        }

        ledc_timer_config_t timer = {
            .speed_mode      = PWM_MODE,
            .duty_resolution = PWM_RESOLUTION,
            .timer_num       = PWM_TIMER,
            .freq_hz         = cfg.pwm_freq_hz,
            .clk_cfg         = LEDC_AUTO_CLK,
            .deconfigure     = false,
        };
        if (esp_err_t err = ledc_timer_config(&timer); err != ESP_OK)
        {
            ESP_LOGE(TAG,
                     "timer config at %lu Hz: %s",
                     static_cast<unsigned long>(cfg.pwm_freq_hz),
                     esp_err_to_name(err));
            return std::unexpected(LED_ERRORS::TIMER_CONFIG_FAILED);
        }

        for (size_t i = 0; i < CHANNEL_COUNT; ++i)
        {
            ledc_channel_config_t channel = {
                .gpio_num   = cfg.gpio[i],
                .speed_mode = PWM_MODE,
                .channel    = LEDC_CHANNELS[i],
                .intr_type  = LEDC_INTR_DISABLE,
                .timer_sel  = PWM_TIMER,
                .duty       = to_hardware_duty(0),
                .hpoint     = 0,
                .sleep_mode = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD,
                .flags      = {.output_invert = 0},
            };
            if (esp_err_t err = ledc_channel_config(&channel); err != ESP_OK)
            {
                ESP_LOGE(TAG,
                         "channel config for %s on gpio %d: %s",
                         CHANNEL_NAMES[i],
                         cfg.gpio[i],
                         esp_err_to_name(err));
                return std::unexpected(LED_ERRORS::CHANNEL_CONFIG_FAILED);
            }
        }

        _ready     = true;
        _luminance = 0.0f;
        write_channels();

        ESP_LOGI(TAG,
                 "ready: a=gpio%d b=gpio%d c=gpio%d at %lu Hz, %lu duty steps",
                 cfg.gpio[0],
                 cfg.gpio[1],
                 cfg.gpio[2],
                 static_cast<unsigned long>(cfg.pwm_freq_hz),
                 static_cast<unsigned long>(PWM_MAX_DUTY + 1));
        ESP_LOGI(TAG,
                 "colour map: red=%s green=%s blue=%s",
                 CHANNEL_NAMES[_colour_channel[0]],
                 CHANNEL_NAMES[_colour_channel[1]],
                 CHANNEL_NAMES[_colour_channel[2]]);
        return {};
    }

    void set_rgb(uint8_t red, uint8_t green, uint8_t blue)
    {
        _colour_linear[_colour_channel[0]] = _srgb_to_linear[red];
        _colour_linear[_colour_channel[1]] = _srgb_to_linear[green];
        _colour_linear[_colour_channel[2]] = _srgb_to_linear[blue];
        write_channels();
    }

    void set_brightness(uint8_t level)
    {
        _luminance = _level_to_luminance[level];
        write_channels();
    }

    void set_channel_gain(Channel channel, uint8_t level)
    {
        // Same perceptual curve as the master brightness, so half on a channel
        // looks like half, not like 18% duty.
        _gain[static_cast<size_t>(channel)] = _level_to_luminance[level];
        write_channels();
    }

    uint32_t channel_duty(Channel channel)
    {
        return _duty[static_cast<size_t>(channel)];
    }

    const char* channel_name(Channel channel)
    {
        return CHANNEL_NAMES[static_cast<size_t>(channel)];
    }

    const char* error_to_string(LED_ERRORS err)
    {
        switch (err)
        {
        case LED_ERRORS::TIMER_CONFIG_FAILED:
            return "LEDC timer config failed";
        case LED_ERRORS::CHANNEL_CONFIG_FAILED:
            return "LEDC channel config failed";
        }
        return "unknown";
    }

}  // namespace LED_DRIVER
