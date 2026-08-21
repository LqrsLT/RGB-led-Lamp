#include "lamp_console.hpp"

#include "lamp_state.hpp"
#include "led_driver.hpp"

#if LAMP_MATTER_ENABLED
    #include "matter_handler.hpp"

    #include <esp_matter_console.h>
#endif

#include <esp_console.h>
#include <esp_log.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string_view>

static const char* TAG = "LampConsole";

namespace LAMP_CONSOLE
{

    namespace
    {

        constexpr long PERCENT_MAX = 100;
        constexpr long RGB_MAX     = 0xFFFFFF;
        constexpr int HEX_BASE     = 16;
        constexpr int DECIMAL_BASE = 10;

        const char* const HELP_TEXT =
            "lamp on|off|level <0-100>|rgb <rrggbb>|red|green|blue on|off|<0-100>|status";

        constexpr std::array<LED_DRIVER::Channel, LAMP_STATE::CHANNEL_COUNT> CHANNELS = {
            LED_DRIVER::Channel::RED,
            LED_DRIVER::Channel::GREEN,
            LED_DRIVER::Channel::BLUE,
        };

        // Percent of perceived brightness to the driver's 0..255 level, the same
        // scale a Home app slider works in.
        uint8_t percent_to_brightness(long percent)
        {
            if (percent < 0)
            {
                percent = 0;
            }
            if (percent > PERCENT_MAX)
            {
                percent = PERCENT_MAX;
            }
            return static_cast<uint8_t>((percent * 255 + 50) / PERCENT_MAX);
        }

        long brightness_to_percent(uint8_t brightness)
        {
            return (static_cast<long>(brightness) * PERCENT_MAX + 127) / 255;
        }

        bool parse_number(const char* text, int base, long* out)
        {
            char* end        = nullptr;
            const long value = strtol(text, &end, base);
            if (end == text || *end != '\0')
            {
                return false;
            }
            *out = value;
            return true;
        }

        // Matter's attribute store has to be told about a change made here, or the
        // Home app keeps showing the colour it last set.
        void mirror_to_matter()
        {
#if LAMP_MATTER_ENABLED
            MATTER_HANDLER::report_state();
#endif
        }

        // Which channel a word names, if any.
        std::optional<size_t> channel_index(std::string_view word)
        {
            for (size_t i = 0; i < CHANNELS.size(); ++i)
            {
                if (word == LAMP_STATE::channel_name(CHANNELS[i]))
                {
                    return i;
                }
            }
            return std::nullopt;
        }

        void print_status()
        {
            const LAMP_STATE::Snapshot state = LAMP_STATE::get();
            printf("lamp %s, brightness %ld%% (level %u), colour #%06lx\n",
                   state.on ? "on" : "off",
                   brightness_to_percent(state.brightness),
                   state.brightness,
                   static_cast<unsigned long>(state.rgb));

            for (size_t i = 0; i < CHANNELS.size(); ++i)
            {
                printf("  %-5s %-3s at %ld%%, duty %5lu of 16383\n",
                       LAMP_STATE::channel_name(CHANNELS[i]),
                       state.channel_on[i] ? "on" : "off",
                       brightness_to_percent(state.channel_level[i]),
                       static_cast<unsigned long>(LED_DRIVER::channel_duty(CHANNELS[i])));
            }
        }

        // `lamp red off`, `lamp green 40`. One channel's switch and trim.
        esp_err_t run_channel(size_t channel, int argc, char** argv)
        {
            if (argc < 1)
            {
                printf("%s takes on, off, or a percent\n",
                       LAMP_STATE::channel_name(CHANNELS[channel]));
                return ESP_ERR_INVALID_ARG;
            }

            const std::string_view what(argv[0]);
            if (what == "on" || what == "off")
            {
                LAMP_STATE::set_channel_on(CHANNELS[channel], what == "on");
                return ESP_OK;
            }

            long percent = 0;
            if (!parse_number(argv[0], DECIMAL_BASE, &percent) || percent < 0
                || percent > PERCENT_MAX)
            {
                printf("%s takes on, off, or a percent 0 to 100\n",
                       LAMP_STATE::channel_name(CHANNELS[channel]));
                return ESP_ERR_INVALID_ARG;
            }
            LAMP_STATE::set_channel_level(CHANNELS[channel], percent_to_brightness(percent));
            return ESP_OK;
        }

        // Takes the arguments after the command name, so both console back ends
        // hand it the same thing.
        esp_err_t run(int argc, char** argv)
        {
            if (argc < 1)
            {
                printf("%s\n", HELP_TEXT);
                return ESP_OK;
            }

            const std::string_view verb(argv[0]);

            if (verb == "on" || verb == "off")
            {
                LAMP_STATE::set_on(verb == "on");
            }
            else if (verb == "level")
            {
                long percent = 0;
                if (argc < 2 || !parse_number(argv[1], DECIMAL_BASE, &percent) || percent < 0
                    || percent > PERCENT_MAX)
                {
                    printf("level takes a percent, 0 to 100\n");
                    return ESP_ERR_INVALID_ARG;
                }
                LAMP_STATE::set_brightness(percent_to_brightness(percent));
            }
            else if (verb == "rgb")
            {
                long rgb = 0;
                if (argc < 2 || !parse_number(argv[1], HEX_BASE, &rgb) || rgb < 0 || rgb > RGB_MAX)
                {
                    printf("rgb takes six hex digits, for example ff8800\n");
                    return ESP_ERR_INVALID_ARG;
                }
                LAMP_STATE::set_rgb(static_cast<uint32_t>(rgb));
            }
            else if (verb == "status")
            {
                print_status();
                return ESP_OK;
            }
            else if (const std::optional<size_t> channel = channel_index(verb); channel)
            {
                if (esp_err_t err = run_channel(*channel, argc - 1, argv + 1); err != ESP_OK)
                {
                    return err;
                }
            }
            else
            {
                printf("%s\n", HELP_TEXT);
                return ESP_ERR_INVALID_ARG;
            }

            mirror_to_matter();
            print_status();
            return ESP_OK;
        }

#if LAMP_MATTER_ENABLED && CONFIG_ENABLE_CHIP_SHELL

        std::expected<void, CONSOLE_ERRORS> start_chip_shell()
        {
            static const esp_matter::console::command_t command = {
                .name        = "lamp",
                .description = HELP_TEXT,
                .handler     = run,
            };

            if (esp_matter::console::add_commands(&command, 1) != ESP_OK)
            {
                return std::unexpected(CONSOLE_ERRORS::REGISTER_FAILED);
            }
            if (esp_matter::console::init() != ESP_OK)
            {
                return std::unexpected(CONSOLE_ERRORS::REPL_START_FAILED);
            }

            ESP_LOGI(TAG, "console ready, `matter esp lamp status` to see the lamp");
            return {};
        }

#endif

        // The plain console hands the command name in as well, the chip shell does
        // not. Strip it so run() sees the same arguments either way.
        int repl_handler(int argc, char** argv)
        {
            return run(argc - 1, argv + 1) == ESP_OK ? 0 : 1;
        }

        std::expected<void, CONSOLE_ERRORS> start_repl()
        {
            esp_console_repl_t* repl              = nullptr;
            esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
            repl_config.prompt                    = "lamp>";

            esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
            if (esp_err_t err = esp_console_new_repl_uart(&uart_config, &repl_config, &repl);
                err != ESP_OK)
            {
                ESP_LOGE(TAG, "console uart: %s", esp_err_to_name(err));
                return std::unexpected(CONSOLE_ERRORS::REPL_START_FAILED);
            }

            const esp_console_cmd_t command = {
                .command        = "lamp",
                .help           = HELP_TEXT,
                .hint           = nullptr,
                .func           = repl_handler,
                .argtable       = nullptr,
                .func_w_context = nullptr,
                .context        = nullptr,
            };
            if (esp_console_cmd_register(&command) != ESP_OK)
            {
                return std::unexpected(CONSOLE_ERRORS::REGISTER_FAILED);
            }
            esp_console_register_help_command();

            if (esp_err_t err = esp_console_start_repl(repl); err != ESP_OK)
            {
                ESP_LOGE(TAG, "console start: %s", esp_err_to_name(err));
                return std::unexpected(CONSOLE_ERRORS::REPL_START_FAILED);
            }

            ESP_LOGI(TAG, "console ready, `lamp status` to see the lamp");
            return {};
        }

    }  // namespace

    std::expected<void, CONSOLE_ERRORS> start([[maybe_unused]] bool matter_running)
    {
#if LAMP_MATTER_ENABLED && CONFIG_ENABLE_CHIP_SHELL
        // With Matter up, the chip shell reads the UART. A second reader on the
        // same port would eat half the characters. Without Matter the port is
        // free, so the lamp can have its own prompt.
        if (matter_running)
        {
            return start_chip_shell();
        }
#endif
        return start_repl();
    }

    const char* error_to_string(CONSOLE_ERRORS err)
    {
        switch (err)
        {
        case CONSOLE_ERRORS::REGISTER_FAILED:
            return "could not register the lamp commands";
        case CONSOLE_ERRORS::REPL_START_FAILED:
            return "could not start the console";
        }
        return "unknown";
    }

}  // namespace LAMP_CONSOLE
