#include "lamp_console.hpp"
#include "lamp_state.hpp"
#include "led_driver.hpp"

#if LAMP_MATTER_ENABLED
    #include "matter_handler.hpp"
#endif

#include <esp_chip_info.h>
#include <esp_flash.h>
#include <esp_log.h>

#include <nvs_flash.h>

#include <array>
#include <driver/gpio.h>

static const char* TAG = "lamp";

namespace
{

// A Kconfig bool that is off is not defined at all, so it can only be read by
// the preprocessor. Hoist it into a constant the rest of the file can use.
#if CONFIG_LAMP_ACTIVE_LOW
    constexpr bool ACTIVE_LOW = true;
#else
    constexpr bool ACTIVE_LOW = false;
#endif

#if LAMP_MATTER_ENABLED
    constexpr bool WITH_MATTER = true;
#else
    constexpr bool WITH_MATTER = false;
#endif

    // Which output carries the red, green and blue emitter. It is Kconfig
    // rather than wiring because the stars go on in whatever order they go on,
    // and the colour each one turns out to be is only known once it lights.
    constexpr std::array<LED_DRIVER::Channel, LED_DRIVER::CHANNEL_COUNT> COLOUR_CHANNELS = {
        static_cast<LED_DRIVER::Channel>(CONFIG_LAMP_CHANNEL_RED),
        static_cast<LED_DRIVER::Channel>(CONFIG_LAMP_CHANNEL_GREEN),
        static_cast<LED_DRIVER::Channel>(CONFIG_LAMP_CHANNEL_BLUE),
    };

    constexpr std::array<int, LED_DRIVER::CHANNEL_COUNT> CHANNEL_GPIOS = {
        CONFIG_LAMP_GPIO_CH_A,
        CONFIG_LAMP_GPIO_CH_B,
        CONFIG_LAMP_GPIO_CH_C,
    };

    // GPIOs held low as the opto LEDs' ground return, -1 where a real GND pin is used
    constexpr std::array<int, LED_DRIVER::CHANNEL_COUNT> RETURN_GPIOS = {
        CONFIG_LAMP_GPIO_RET_A,
        CONFIG_LAMP_GPIO_RET_B,
        CONFIG_LAMP_GPIO_RET_C,
    };
    constexpr int NO_PIN = -1;

    // A return pin that fails only leaves its channel dark, so warn and carry on.
    void drive_return_pins_low()
    {
        for (const int pin : RETURN_GPIOS)
        {
            if (pin == NO_PIN)
            {
                continue;
            }
            const gpio_config_t io = {
                .pin_bit_mask = 1ULL << pin,
                .mode         = GPIO_MODE_OUTPUT,
                .pull_up_en   = GPIO_PULLUP_DISABLE,
                .pull_down_en = GPIO_PULLDOWN_DISABLE,
                .intr_type    = GPIO_INTR_DISABLE,
            };
            // level first, so the pin never shows a high blip when it becomes an output
            esp_err_t err = gpio_set_level(static_cast<gpio_num_t>(pin), 0);
            if (err == ESP_OK)
            {
                err = gpio_config(&io);
            }
            if (err != ESP_OK)
            {
                ESP_LOGW(
                    TAG, "return pin %d: %s, that channel stays dark", pin, esp_err_to_name(err));
            }
        }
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
                 "channels: a=%d b=%d c=%d, %d Hz, %s",
                 CHANNEL_GPIOS[0],
                 CHANNEL_GPIOS[1],
                 CHANNEL_GPIOS[2],
                 CONFIG_LAMP_PWM_FREQ_HZ,
                 ACTIVE_LOW ? "active low" : "active high");
        ESP_LOGI(TAG, "returns: a=%d b=%d c=%d", RETURN_GPIOS[0], RETURN_GPIOS[1], RETURN_GPIOS[2]);
        ESP_LOGI(TAG, "control: %s", WITH_MATTER ? "matter and console" : "console only");
    }

    // NVS holds the Matter fabric and the persisted lamp attributes. A full or
    // outdated partition fails the init, and erasing it costs the pairing but
    // gets the lamp back on its feet.
    esp_err_t nvs_init()
    {
        esp_err_t err = nvs_flash_init();
        if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
        {
            ESP_LOGW(TAG, "erasing nvs: %s", esp_err_to_name(err));
            if (esp_err_t erased = nvs_flash_erase(); erased != ESP_OK)
            {
                return erased;
            }
            err = nvs_flash_init();
        }
        return err;
    }

}  // namespace

extern "C" void app_main(void)
{
    log_boot_banner();

    if (esp_err_t err = nvs_init(); err != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs init: %s", esp_err_to_name(err));
        ESP_LOGE(TAG, "commissioning and lamp state will not survive a reboot");
    }

    drive_return_pins_low();

    const LED_DRIVER::Config cfg = {
        .gpio            = CHANNEL_GPIOS,
        .colour_channels = COLOUR_CHANNELS,
        .pwm_freq_hz     = CONFIG_LAMP_PWM_FREQ_HZ,
        .active_low      = ACTIVE_LOW,
    };

    if (auto ready = LED_DRIVER::init(cfg); !ready)
    {
        ESP_LOGE(TAG, "led driver init: %s", LED_DRIVER::error_to_string(ready.error()));
        ESP_LOGE(TAG, "the lamp stays dark, the rest of the firmware still comes up");
    }

    bool matter_running = false;

#if LAMP_MATTER_ENABLED
    if (auto started = MATTER_HANDLER::start(); started)
    {
        // Matter restored the last state and rendered it. Nothing else to do.
        matter_running = true;
    }
    else
    {
        ESP_LOGE(TAG, "matter: %s", MATTER_HANDLER::error_to_string(started.error()));
        ESP_LOGE(TAG, "no google home control this boot, the console still works");
        LAMP_STATE::apply();
    }
#else
    LAMP_STATE::apply();
#endif

    if (auto console = LAMP_CONSOLE::start(matter_running); !console)
    {
        ESP_LOGE(TAG, "console: %s", LAMP_CONSOLE::error_to_string(console.error()));
    }
}
