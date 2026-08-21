#include <esp_chip_info.h>
#include <esp_err.h>
#include <esp_flash.h>
#include <esp_log.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <driver/ledc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char* TAG = "lamp";

namespace
{

    // One timer feeds all three channels so red, green and blue switch in lockstep.
    // 13 bits gives 8192 steps, which keeps the low end of a fade smooth. The APB
    // clock is 80 MHz, so freq * 8192 has to stay under that: 4 kHz is well inside.
    constexpr ledc_timer_bit_t PWM_RESOLUTION = LEDC_TIMER_13_BIT;
    constexpr uint32_t PWM_MAX_DUTY           = (1u << 13) - 1u;
    constexpr ledc_mode_t PWM_MODE            = LEDC_LOW_SPEED_MODE;
    constexpr ledc_timer_t PWM_TIMER          = LEDC_TIMER_0;

    // Smoke test timing: one full hue sweep every ~12 seconds, updated at 50 Hz.
    constexpr int SWEEP_STEPS         = 600;
    constexpr uint32_t SWEEP_DELAY_MS = 20;

    struct Channel
    {
        const char* name;
        int gpio;
        ledc_channel_t channel;
    };

    constexpr std::array<Channel, 3> CHANNELS = {
        {
         {"red", CONFIG_LAMP_GPIO_RED, LEDC_CHANNEL_0},
         {"green", CONFIG_LAMP_GPIO_GREEN, LEDC_CHANNEL_1},
         {"blue", CONFIG_LAMP_GPIO_BLUE, LEDC_CHANNEL_2},
         }
    };

// A Kconfig bool that is off is not defined at all, so it can only be read by
// the preprocessor. Hoist it into a constant the rest of the file can use.
#if CONFIG_LAMP_ACTIVE_LOW
    constexpr bool ACTIVE_LOW = true;
#else
    constexpr bool ACTIVE_LOW = false;
#endif

    // A high-side P-MOSFET or an inverting gate driver turns the channel on with a
    // low output, so the duty has to be flipped on the way to the hardware.
    constexpr uint32_t to_hardware_duty(uint32_t duty)
    {
        return ACTIVE_LOW ? PWM_MAX_DUTY - duty : duty;
    }

    esp_err_t pwm_init()
    {
        ledc_timer_config_t timer = {
            .speed_mode      = PWM_MODE,
            .duty_resolution = PWM_RESOLUTION,
            .timer_num       = PWM_TIMER,
            .freq_hz         = CONFIG_LAMP_PWM_FREQ_HZ,
            .clk_cfg         = LEDC_AUTO_CLK,
            .deconfigure     = false,
        };
        if (esp_err_t err = ledc_timer_config(&timer); err != ESP_OK)
        {
            ESP_LOGE(TAG, "ledc timer config: %s", esp_err_to_name(err));
            return err;
        }

        for (const Channel& ch : CHANNELS)
        {
            ledc_channel_config_t cfg = {
                .gpio_num   = ch.gpio,
                .speed_mode = PWM_MODE,
                .channel    = ch.channel,
                .intr_type  = LEDC_INTR_DISABLE,
                .timer_sel  = PWM_TIMER,
                .duty       = to_hardware_duty(0),
                .hpoint     = 0,
                .sleep_mode = LEDC_SLEEP_MODE_NO_ALIVE_NO_PD,
                .flags      = {.output_invert = 0},
            };
            if (esp_err_t err = ledc_channel_config(&cfg); err != ESP_OK)
            {
                ESP_LOGE(TAG,
                         "ledc channel config for %s on gpio %d: %s",
                         ch.name,
                         ch.gpio,
                         esp_err_to_name(err));
                return err;
            }
        }
        return ESP_OK;
    }

    // Duties are 0..PWM_MAX_DUTY, one per channel, in CHANNELS order.
    void set_rgb(const std::array<uint32_t, 3>& duties)
    {
        for (size_t i = 0; i < CHANNELS.size(); ++i)
        {
            ledc_set_duty(PWM_MODE, CHANNELS[i].channel, to_hardware_duty(duties[i]));
            ledc_update_duty(PWM_MODE, CHANNELS[i].channel);
        }
    }

    // Full-saturation, full-value hue sweep. Enough to prove all three channels
    // light up and mix; the real colour model lands with the Matter layer.
    std::array<uint32_t, 3> hue_to_duties(int hue_degrees)
    {
        const int sector = (hue_degrees / 60) % 6;
        const float ramp = (hue_degrees % 60) / 60.0f;
        const auto full  = static_cast<float>(PWM_MAX_DUTY);

        float rgb[3] = {0.0f, 0.0f, 0.0f};
        switch (sector)
        {
        case 0:
            rgb[0] = 1.0f;
            rgb[1] = ramp;
            break;
        case 1:
            rgb[0] = 1.0f - ramp;
            rgb[1] = 1.0f;
            break;
        case 2:
            rgb[1] = 1.0f;
            rgb[2] = ramp;
            break;
        case 3:
            rgb[1] = 1.0f - ramp;
            rgb[2] = 1.0f;
            break;
        case 4:
            rgb[2] = 1.0f;
            rgb[0] = ramp;
            break;
        default:
            rgb[2] = 1.0f - ramp;
            rgb[0] = 1.0f;
            break;
        }

        return {static_cast<uint32_t>(rgb[0] * full),
                static_cast<uint32_t>(rgb[1] * full),
                static_cast<uint32_t>(rgb[2] * full)};
    }

    void log_boot_banner()
    {
        esp_chip_info_t chip = {};
        esp_chip_info(&chip);

        uint32_t flash_size = 0;
        if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK)
        {
            flash_size = 0;
        }

        ESP_LOGI(TAG, "RGB LED Lamp - hello world");
        ESP_LOGI(TAG,
                 "chip: %d cores, rev %d, flash %lu MB",
                 chip.cores,
                 chip.revision,
                 static_cast<unsigned long>(flash_size / (1024 * 1024)));
        ESP_LOGI(TAG,
                 "channels: red=%d green=%d blue=%d, %d Hz, %s",
                 CONFIG_LAMP_GPIO_RED,
                 CONFIG_LAMP_GPIO_GREEN,
                 CONFIG_LAMP_GPIO_BLUE,
                 CONFIG_LAMP_PWM_FREQ_HZ,
                 ACTIVE_LOW ? "active low" : "active high");
    }

}  // namespace

extern "C" void app_main(void)
{
    log_boot_banner();

    if (pwm_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "PWM init failed, lamp stays dark");
        return;
    }

    ESP_LOGI(TAG, "sweeping hue - each channel should fade in and out in turn");

    int step = 0;
    while (true)
    {
        set_rgb(hue_to_duties(step * 360 / SWEEP_STEPS));
        step = (step + 1) % SWEEP_STEPS;
        vTaskDelay(pdMS_TO_TICKS(SWEEP_DELAY_MS));
    }
}
