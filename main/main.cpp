#include "led_driver.hpp"

#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_log.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <driver/uart.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char* TAG = "lamp";

namespace
{

    // Full white while brightness is the thing under test. The channels are not
    // balanced against each other yet, so this will not be a neutral white until
    // the real emitters are measured.
    constexpr uint8_t COLOUR_RED   = 255;
    constexpr uint8_t COLOUR_GREEN = 255;
    constexpr uint8_t COLOUR_BLUE  = 255;

    // One step per brightness level, so a full sweep is 256 steps. At 15 ms that
    // is 3.8 seconds each way, slow enough to see where the ramp is uneven.
    constexpr uint32_t RAMP_STEP_MS = 15;

    // Hold at black for a beat each cycle, so "off" is visibly distinct from
    // "very dim" and the bottom of the curve can be judged.
    constexpr uint32_t OFF_HOLD_MS = 1000;

    // 256 steps at 15 ms is 66 lines a second, which is unreadable. Every 16th
    // level is about four lines a second.
    constexpr int LOG_EVERY_LEVELS = 16;

    // Console input. The read timeout doubles as the ramp's pacing.
    constexpr uart_port_t CONSOLE_UART = UART_NUM_0;
    constexpr int CONSOLE_RX_BUF       = 256;
    constexpr size_t INPUT_MAX         = 8;

// A Kconfig bool that is off is not defined at all, so it can only be read by
// the preprocessor. Hoist it into a constant the rest of the file can use.
#if CONFIG_LAMP_ACTIVE_LOW
    constexpr bool ACTIVE_LOW = true;
#else
    constexpr bool ACTIVE_LOW = false;
#endif

    // Percent of perceived brightness, 0..100, to the driver's 0..255 level.
    uint8_t percent_to_level(int percent)
    {
        if (percent < 0)
        {
            percent = 0;
        }
        if (percent > 100)
        {
            percent = 100;
        }
        return static_cast<uint8_t>((percent * 255 + 50) / 100);
    }

    void log_setting(int percent, uint8_t level)
    {
        const uint32_t duty = LED_DRIVER::channel_duty_red();
        ESP_LOGI(TAG,
                 "%3d%% brightness -> level %3u -> duty %5lu of 16383 (%2lu%% duty)",
                 percent,
                 level,
                 static_cast<unsigned long>(duty),
                 static_cast<unsigned long>(duty * 100 / 16383));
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

    // Show what the perceptual curve does across its range, so the numbers can be
    // checked against a meter instead of taken on trust.
    void log_brightness_curve()
    {
        constexpr int SAMPLES[] = {0, 10, 25, 50, 75, 100};

        LED_DRIVER::set_rgb(COLOUR_RED, COLOUR_GREEN, COLOUR_BLUE);
        for (int percent : SAMPLES)
        {
            const uint8_t level = percent_to_level(percent);
            LED_DRIVER::set_brightness(level);
            log_setting(percent, level);
        }
        LED_DRIVER::set_brightness(0);
    }

    void log_help()
    {
        ESP_LOGI(TAG, "type a number 0-100 and press enter to hold that brightness");
        ESP_LOGI(TAG, "type r to resume the automatic ramp");
    }

    esp_err_t console_init()
    {
        return uart_driver_install(CONSOLE_UART, CONSOLE_RX_BUF, 0, 0, nullptr, 0);
    }

    // Collects characters until a newline. Returns true when a complete line is
    // ready in out. Blocks for at most wait_ms, which paces the caller's loop.
    bool console_read_line(char* out, size_t out_size, uint32_t wait_ms)
    {
        static char buffer[INPUT_MAX + 1] = {};
        static size_t used                = 0;

        uint8_t ch = 0;
        int got    = uart_read_bytes(CONSOLE_UART, &ch, 1, pdMS_TO_TICKS(wait_ms));
        if (got != 1)
        {
            return false;
        }

        if (ch == '\r' || ch == '\n')
        {
            if (used == 0)
            {
                return false;
            }
            buffer[used] = '\0';
            strncpy(out, buffer, out_size - 1);
            out[out_size - 1] = '\0';
            used              = 0;
            return true;
        }

        // Anything longer than a three digit number is a mistake. Start over
        // rather than silently truncating.
        if (used >= INPUT_MAX)
        {
            used = 0;
        }
        buffer[used++] = static_cast<char>(ch);
        return false;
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

    if (esp_err_t err = console_init(); err != ESP_OK)
    {
        ESP_LOGW(TAG, "console input unavailable: %s, ramping only", esp_err_to_name(err));
    }
    log_help();

    LED_DRIVER::set_rgb(COLOUR_RED, COLOUR_GREEN, COLOUR_BLUE);

    bool ramping = true;
    int level    = 0;
    int step     = 1;

    while (true)
    {
        char line[INPUT_MAX + 1] = {};
        if (console_read_line(line, sizeof(line), RAMP_STEP_MS))
        {
            if (line[0] == 'r' || line[0] == 'R')
            {
                ramping = true;
                level   = 0;
                step    = 1;
                ESP_LOGI(TAG, "ramping");
            }
            else
            {
                const int percent  = atoi(line);
                const uint8_t held = percent_to_level(percent);
                ramping            = false;
                LED_DRIVER::set_brightness(held);
                log_setting(percent, held);
            }
            continue;
        }

        if (!ramping)
        {
            continue;
        }

        LED_DRIVER::set_brightness(static_cast<uint8_t>(level));

        if (level % LOG_EVERY_LEVELS == 0 || level == 255)
        {
            log_setting(level * 100 / 255, static_cast<uint8_t>(level));
        }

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

            LED_DRIVER::set_brightness(0);
            ESP_LOGI(TAG, "off for %lu ms", static_cast<unsigned long>(OFF_HOLD_MS));
            vTaskDelay(pdMS_TO_TICKS(OFF_HOLD_MS));
        }
    }
}
