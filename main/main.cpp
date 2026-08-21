#include "led_driver.hpp"

#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_log.h>

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char* TAG = "lamp";

namespace
{

    // Full white while the brightness ramp is the thing under test. The channels
    // are not balanced against each other yet, so this will not be a neutral white
    // until M1 measures the real emitters.
    constexpr uint8_t COLOUR_RED   = 255;
    constexpr uint8_t COLOUR_GREEN = 255;
    constexpr uint8_t COLOUR_BLUE  = 255;

    // One step per brightness level, so a full sweep is 256 steps. At 15 ms that
    // is 3.8 seconds each way, slow enough to see where the ramp is uneven.
    constexpr uint32_t RAMP_STEP_MS = 15;

// A Kconfig bool that is off is not defined at all, so it can only be read by
// the preprocessor. Hoist it into a constant the rest of the file can use.
#if CONFIG_LAMP_ACTIVE_LOW
    constexpr bool ACTIVE_LOW = true;
#else
    constexpr bool ACTIVE_LOW = false;
#endif

    void log_boot_banner()
    {
        esp_chip_info_t chip = {};
        esp_chip_info(&chip);

        uint32_t flash_size = 0;
        if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK)
        {
            flash_size = 0;
        }

        ESP_LOGI(TAG, "RGB LED Lamp");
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

    // Show what the perceptual curve actually does, so the numbers can be checked
    // against a meter instead of taken on trust.
    void log_brightness_curve()
    {
        constexpr uint8_t SAMPLES[] = {0, 26, 64, 128, 191, 255};

        LED_DRIVER::set_rgb(COLOUR_RED, COLOUR_GREEN, COLOUR_BLUE);
        for (uint8_t level : SAMPLES)
        {
            LED_DRIVER::set_brightness(level);
            const uint32_t duty = LED_DRIVER::channel_duty_red();
            ESP_LOGI(TAG,
                     "level %3u (%3u%% perceived) -> duty %5lu (%2lu%%)",
                     level,
                     static_cast<unsigned>(level * 100 / 255),
                     static_cast<unsigned long>(duty),
                     static_cast<unsigned long>(duty * 100 / 16383));
        }
        LED_DRIVER::set_brightness(0);
    }

}  // namespace

extern "C" void app_main(void)
{
    log_boot_banner();

    const LED_DRIVER::Config cfg = {
        .gpio_red    = CONFIG_LAMP_GPIO_RED,
        .gpio_green  = CONFIG_LAMP_GPIO_GREEN,
        .gpio_blue   = CONFIG_LAMP_GPIO_BLUE,
        .pwm_freq_hz = CONFIG_LAMP_PWM_FREQ_HZ,
        .active_low  = ACTIVE_LOW,
    };

    if (auto ready = LED_DRIVER::init(cfg); !ready)
    {
        ESP_LOGE(TAG, "led driver init: %s", LED_DRIVER::error_to_string(ready.error()));
        ESP_LOGE(TAG, "lamp stays dark");
        return;
    }

    log_brightness_curve();

    ESP_LOGI(TAG,
             "ramping 0 to 100%% and back, %lu ms per level",
             static_cast<unsigned long>(RAMP_STEP_MS));

    LED_DRIVER::set_rgb(COLOUR_RED, COLOUR_GREEN, COLOUR_BLUE);

    int level = 0;
    int step  = 1;
    while (true)
    {
        LED_DRIVER::set_brightness(static_cast<uint8_t>(level));

        level += step;
        if (level >= 255)
        {
            level = 255;
            step  = -1;
        }
        else if (level <= 0)
        {
            level = 0;
            step  = 1;
        }

        vTaskDelay(pdMS_TO_TICKS(RAMP_STEP_MS));
    }
}
