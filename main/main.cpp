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
