#include "matter_handler.hpp"

#include "lamp_state.hpp"

#include <esp_log.h>
#include <esp_matter.h>
#include <esp_matter_console.h>

#include <array>
#include <cinttypes>
#include <cmath>

static const char* TAG = "MatterHandler";

using namespace esp_matter;
using namespace esp_matter::attribute;
using namespace esp_matter::endpoint;
using namespace chip::app::Clusters;

namespace MATTER_HANDLER
{

    namespace
    {

        // Matter's brightness axis. 0 is reserved and 255 is the null marker for
        // the nullable CurrentLevel, so the usable range is 1..254.
        constexpr uint8_t LEVEL_MIN  = 1;
        constexpr uint8_t LEVEL_MAX  = 254;
        constexpr uint8_t LEVEL_NULL = 255;

        // Hue and saturation are 0..254 in Matter, not 0..255.
        constexpr float HUE_MAX = 254.0f;
        constexpr float SAT_MAX = 254.0f;

        // Colour temperature range the lamp advertises: 6500 K to 2000 K. The
        // defaults are zero, which is not a range any controller can use.
        constexpr uint16_t MIREDS_MIN = 153;
        constexpr uint16_t MIREDS_MAX = 500;

        // Warm white, the colour temperature a fresh lamp reports.
        constexpr uint16_t MIREDS_DEFAULT = 370;

        // ColorCapabilities is a bitmap the controller reads to decide which
        // colour controls to show. esp-matter fills in the feature map when a
        // feature is added but leaves this attribute alone, so set it by hand:
        // hue/saturation, xy and colour temperature.
        constexpr uint16_t COLOUR_CAPABILITIES = 0x01 | 0x08 | 0x10;

        constexpr std::array<LED_DRIVER::Channel, LAMP_STATE::CHANNEL_COUNT> CHANNELS = {
            LED_DRIVER::Channel::A,
            LED_DRIVER::Channel::B,
            LED_DRIVER::Channel::C,
        };

        uint16_t _endpoint_id = 0;

        // One dimmable light per output, so a controller can dim or switch a
        // single emitter. Matter has no per channel concept inside a colour
        // light, so extra endpoints are the only way to address them.
        //
        // They are created in a, b, c order and keep that order for good: the
        // endpoint ids are stored in the fabric, so renumbering them would make
        // every controller point at the wrong emitter.
        std::array<uint16_t, LAMP_STATE::CHANNEL_COUNT> _channel_endpoint = {};

        // Google Home writes CurrentX and CurrentY as two separate writes.
        // Converting after the first one shows a wrong colour for a frame, so
        // hold the halves until both have landed.
        struct PendingXY
        {
            uint16_t x;
            uint16_t y;
            bool x_set;
            bool y_set;
        };

        PendingXY _pending_xy = {};

        // Matter's level and the driver's brightness are both linear. The
        // perceptual curve lives in led_driver, so bending it here would apply it
        // twice.
        uint8_t level_to_brightness(uint8_t level)
        {
            return static_cast<uint8_t>(static_cast<uint16_t>(level) * 255 / LEVEL_MAX);
        }

        uint8_t brightness_to_level(uint8_t brightness)
        {
            const uint16_t level = static_cast<uint16_t>(brightness) * LEVEL_MAX / 255;
            if (level < LEVEL_MIN)
            {
                return LEVEL_MIN;
            }
            if (level > LEVEL_MAX)
            {
                return LEVEL_MAX;
            }
            return static_cast<uint8_t>(level);
        }

        // sRGB transfer function, linear light to a display value.
        uint8_t srgb_gamma(float value)
        {
            if (value <= 0.0f)
            {
                return 0;
            }
            if (value >= 1.0f)
            {
                return 255;
            }
            const float encoded = (value <= 0.0031308f)
                                      ? (12.92f * value)
                                      : (1.055f * powf(value, 1.0f / 2.4f) - 0.055f);
            const int scaled    = static_cast<int>(encoded * 255.0f + 0.5f);
            return static_cast<uint8_t>(scaled < 0 ? 0 : (scaled > 255 ? 255 : scaled));
        }

        // And back, a display value to linear light.
        float srgb_inv_gamma(uint8_t value)
        {
            const float c = value / 255.0f;
            return (c <= 0.04045f) ? (c / 12.92f) : powf((c + 0.055f) / 1.055f, 2.4f);
        }

        uint8_t to_byte(float value)
        {
            const int scaled = static_cast<int>(value * 255.0f + 0.5f);
            return static_cast<uint8_t>(scaled < 0 ? 0 : (scaled > 255 ? 255 : scaled));
        }

        uint32_t pack_rgb(uint8_t red, uint8_t green, uint8_t blue)
        {
            return (static_cast<uint32_t>(red) << 16) | (static_cast<uint32_t>(green) << 8) | blue;
        }

        // CurrentX and CurrentY are CIE chromaticity mapped onto 0..65535. Take
        // Y as 1, so the colour comes out at full brightness and LevelControl
        // carries the intensity on its own.
        uint32_t xy16_to_rgb(uint16_t x16, uint16_t y16)
        {
            const float x = x16 / 65535.0f;
            float y       = y16 / 65535.0f;
            if (y < 1e-4f)
            {
                y = 1e-4f;
            }

            const float big_x = x / y;
            const float big_y = 1.0f;
            const float big_z = (1.0f - x - y) / y;

            float red   = 3.2404542f * big_x - 1.5371385f * big_y - 0.4985314f * big_z;
            float green = -0.9692660f * big_x + 1.8760108f * big_y + 0.0415560f * big_z;
            float blue  = 0.0556434f * big_x - 0.2040259f * big_y + 1.0572252f * big_z;

            red   = red < 0.0f ? 0.0f : red;
            green = green < 0.0f ? 0.0f : green;
            blue  = blue < 0.0f ? 0.0f : blue;

            // Normalise so the brightest channel is 1. Colour is a direction here,
            // not an amount.
            const float peak = fmaxf(red, fmaxf(green, blue));
            if (peak > 1.0f)
            {
                red /= peak;
                green /= peak;
                blue /= peak;
            }

            return pack_rgb(srgb_gamma(red), srgb_gamma(green), srgb_gamma(blue));
        }

        void rgb_to_xy16(uint32_t rgb, uint16_t* x16, uint16_t* y16)
        {
            const float red   = srgb_inv_gamma((rgb >> 16) & 0xFF);
            const float green = srgb_inv_gamma((rgb >> 8) & 0xFF);
            const float blue  = srgb_inv_gamma(rgb & 0xFF);

            const float big_x = 0.4124564f * red + 0.3575761f * green + 0.1804375f * blue;
            const float big_y = 0.2126729f * red + 0.7151522f * green + 0.0721750f * blue;
            const float big_z = 0.0193339f * red + 0.1191920f * green + 0.9503041f * blue;

            const float sum = big_x + big_y + big_z;
            if (sum < 1e-6f)
            {
                *x16 = 0;
                *y16 = 0;
                return;
            }

            const int x = static_cast<int>((big_x / sum) * 65535.0f + 0.5f);
            const int y = static_cast<int>((big_y / sum) * 65535.0f + 0.5f);
            *x16        = static_cast<uint16_t>(x < 0 ? 0 : (x > 65535 ? 65535 : x));
            *y16        = static_cast<uint16_t>(y < 0 ? 0 : (y > 65535 ? 65535 : y));
        }

        // Matter's hue/saturation encoding, 0..254 both, at full value.
        uint32_t hue_sat_to_rgb(uint8_t hue8, uint8_t sat8)
        {
            const float hue        = (hue8 / HUE_MAX) * 360.0f;
            const float saturation = sat8 / SAT_MAX;
            const float chroma     = saturation;
            const float second     = chroma * (1.0f - fabsf(fmodf(hue / 60.0f, 2.0f) - 1.0f));
            const float base       = 1.0f - chroma;

            float red   = 0.0f;
            float green = 0.0f;
            float blue  = 0.0f;
            if (hue < 60.0f)
            {
                red   = chroma;
                green = second;
            }
            else if (hue < 120.0f)
            {
                red   = second;
                green = chroma;
            }
            else if (hue < 180.0f)
            {
                green = chroma;
                blue  = second;
            }
            else if (hue < 240.0f)
            {
                green = second;
                blue  = chroma;
            }
            else if (hue < 300.0f)
            {
                red  = second;
                blue = chroma;
            }
            else
            {
                red  = chroma;
                blue = second;
            }

            return pack_rgb(to_byte(red + base), to_byte(green + base), to_byte(blue + base));
        }

        void rgb_to_hue_sat(uint32_t rgb, uint8_t* hue8, uint8_t* sat8)
        {
            const float red   = ((rgb >> 16) & 0xFF) / 255.0f;
            const float green = ((rgb >> 8) & 0xFF) / 255.0f;
            const float blue  = (rgb & 0xFF) / 255.0f;

            const float peak   = fmaxf(red, fmaxf(green, blue));
            const float trough = fminf(red, fminf(green, blue));
            const float chroma = peak - trough;

            float hue = 0.0f;
            if (chroma > 1e-6f)
            {
                if (peak == red)
                {
                    hue = fmodf((green - blue) / chroma, 6.0f);
                }
                else if (peak == green)
                {
                    hue = ((blue - red) / chroma) + 2.0f;
                }
                else
                {
                    hue = ((red - green) / chroma) + 4.0f;
                }
                hue *= 60.0f;
                if (hue < 0.0f)
                {
                    hue += 360.0f;
                }
            }

            const float saturation = peak > 1e-6f ? (chroma / peak) : 0.0f;
            *hue8                  = static_cast<uint8_t>((hue / 360.0f) * HUE_MAX + 0.5f);
            *sat8                  = static_cast<uint8_t>(saturation * SAT_MAX + 0.5f);
        }

        // Colour temperature to sRGB, Tanner Helland's black body approximation.
        // An RGB lamp only fakes white, so this is as good as it needs to be.
        uint32_t mireds_to_rgb(uint16_t mireds)
        {
            if (mireds < 1)
            {
                mireds = 1;
            }
            float kelvin = 1000000.0f / static_cast<float>(mireds);
            kelvin       = fminf(fmaxf(kelvin, 1000.0f), 40000.0f);

            const float t = kelvin / 100.0f;
            float red     = 255.0f;
            float green   = 0.0f;
            float blue    = 255.0f;

            if (t > 66.0f)
            {
                red = 329.698727446f * powf(t - 60.0f, -0.1332047592f);
            }
            if (t <= 66.0f)
            {
                green = 99.4708025861f * logf(t) - 161.1195681778f;
            }
            else
            {
                green = 288.1221695283f * powf(t - 60.0f, -0.0755148492f);
            }
            if (t < 66.0f)
            {
                blue = t <= 19.0f ? 0.0f : (138.5177312231f * logf(t - 10.0f) - 305.0447927307f);
            }

            auto clamp_byte = [](float value) -> uint8_t
            {
                if (value < 0.0f)
                {
                    return 0;
                }
                if (value > 255.0f)
                {
                    return 255;
                }
                return static_cast<uint8_t>(value + 0.5f);
            };

            return pack_rgb(clamp_byte(red), clamp_byte(green), clamp_byte(blue));
        }

        bool read_attribute(uint16_t endpoint_id,
                            uint32_t cluster_id,
                            uint32_t attribute_id,
                            esp_matter_attr_val_t* val)
        {
            attribute_t* attr = attribute::get(endpoint_id, cluster_id, attribute_id);
            if (!attr)
            {
                return false;
            }
            return attribute::get_val(attr, val) == ESP_OK;
        }

        // Writes the store without firing the update callback, which is what
        // makes mirroring safe: it cannot bounce back in as a fake controller
        // write. Takes the stack lock itself, so never call it holding the lock.
        void write_attribute(uint16_t endpoint_id,
                             uint32_t cluster_id,
                             uint32_t attribute_id,
                             esp_matter_attr_val_t val)
        {
            esp_err_t err = attribute::report(endpoint_id, cluster_id, attribute_id, &val);
            if (err != ESP_OK)
            {
                ESP_LOGW(TAG,
                         "report cluster 0x%04" PRIx32 " attribute 0x%04" PRIx32 ": %s",
                         cluster_id,
                         attribute_id,
                         esp_err_to_name(err));
            }
        }

        // The other half of a hue/saturation pair, straight out of the store. During
        // a PRE_UPDATE the sibling still holds its committed value, which is both
        // what controllers are showing and what the lamp is showing.
        uint8_t read_byte(uint16_t endpoint_id,
                          uint32_t cluster_id,
                          uint32_t attribute_id,
                          uint8_t fallback)
        {
            esp_matter_attr_val_t val = esp_matter_invalid(nullptr);
            if (!read_attribute(endpoint_id, cluster_id, attribute_id, &val))
            {
                return fallback;
            }
            return val.val.u8;
        }

        void defer_persistence(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id)
        {
            attribute_t* attr = attribute::get(endpoint_id, cluster_id, attribute_id);
            if (attr)
            {
                attribute::set_deferred_persistence(attr);
            }
        }

        void handle_level(const esp_matter_attr_val_t* val)
        {
            if (val->val.u8 == LEVEL_NULL)
            {
                return;
            }
            const uint8_t brightness = level_to_brightness(val->val.u8);
            LAMP_STATE::set_brightness(brightness);
            ESP_LOGI(TAG, "level %u -> brightness %u", val->val.u8, brightness);
        }

        void handle_colour(uint32_t attribute_id, const esp_matter_attr_val_t* val)
        {
            uint32_t rgb   = LAMP_STATE::get().rgb;
            bool converted = false;

            if (attribute_id == ColorControl::Attributes::CurrentX::Id)
            {
                _pending_xy.x     = val->val.u16;
                _pending_xy.x_set = true;
            }
            else if (attribute_id == ColorControl::Attributes::CurrentY::Id)
            {
                _pending_xy.y     = val->val.u16;
                _pending_xy.y_set = true;
            }
            else if (attribute_id == ColorControl::Attributes::CurrentHue::Id)
            {
                // A hue slider writes only hue, so this converts straight away
                // rather than waiting for a saturation that is not coming.
                const uint8_t sat = read_byte(_endpoint_id,
                                              ColorControl::Id,
                                              ColorControl::Attributes::CurrentSaturation::Id,
                                              0);
                rgb               = hue_sat_to_rgb(val->val.u8, sat);
                converted         = true;
            }
            else if (attribute_id == ColorControl::Attributes::CurrentSaturation::Id)
            {
                const uint8_t hue = read_byte(
                    _endpoint_id, ColorControl::Id, ColorControl::Attributes::CurrentHue::Id, 0);
                rgb       = hue_sat_to_rgb(hue, val->val.u8);
                converted = true;
            }
            else if (attribute_id == ColorControl::Attributes::ColorTemperatureMireds::Id)
            {
                rgb       = mireds_to_rgb(val->val.u16);
                converted = true;
            }

            if (_pending_xy.x_set && _pending_xy.y_set)
            {
                rgb               = xy16_to_rgb(_pending_xy.x, _pending_xy.y);
                _pending_xy.x_set = false;
                _pending_xy.y_set = false;
                converted         = true;
            }

            if (converted)
            {
                LAMP_STATE::set_rgb(rgb);
                ESP_LOGI(TAG, "colour -> #%06" PRIx32, rgb);
            }
        }

        // Which output an endpoint drives, or -1 for the colour light and
        // anything else.
        int channel_for_endpoint(uint16_t endpoint_id)
        {
            for (size_t i = 0; i < _channel_endpoint.size(); ++i)
            {
                if (_channel_endpoint[i] != 0 && _channel_endpoint[i] == endpoint_id)
                {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }

        void handle_channel(int channel,
                            uint32_t cluster_id,
                            uint32_t attribute_id,
                            const esp_matter_attr_val_t* val)
        {
            const LED_DRIVER::Channel which = CHANNELS[channel];

            if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id)
            {
                LAMP_STATE::set_channel_on(which, val->val.b);
                ESP_LOGI(TAG,
                         "%s channel -> %s",
                         LAMP_STATE::channel_name(which),
                         val->val.b ? "on" : "off");
            }
            else if (cluster_id == LevelControl::Id
                     && attribute_id == LevelControl::Attributes::CurrentLevel::Id)
            {
                if (val->val.u8 == LEVEL_NULL)
                {
                    return;
                }
                const uint8_t level = level_to_brightness(val->val.u8);
                LAMP_STATE::set_channel_level(which, level);
                ESP_LOGI(TAG, "%s channel level -> %u", LAMP_STATE::channel_name(which), level);
            }
        }

        esp_err_t attribute_update_cb(callback_type_t type,
                                      uint16_t endpoint_id,
                                      uint32_t cluster_id,
                                      uint32_t attribute_id,
                                      esp_matter_attr_val_t* val,
                                      void* /*priv_data*/)
        {
            // PRE_UPDATE runs before the value lands in the store, which is the
            // only type this lamp cares about. Anything else is someone else's.
            if (type != PRE_UPDATE)
            {
                return ESP_OK;
            }

            if (endpoint_id != _endpoint_id)
            {
                if (const int channel = channel_for_endpoint(endpoint_id); channel >= 0)
                {
                    handle_channel(channel, cluster_id, attribute_id, val);
                }
                return ESP_OK;
            }

            if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id)
            {
                LAMP_STATE::set_on(val->val.b);
                ESP_LOGI(TAG, "on/off -> %s", val->val.b ? "on" : "off");
            }
            else if (cluster_id == LevelControl::Id
                     && attribute_id == LevelControl::Attributes::CurrentLevel::Id)
            {
                handle_level(val);
            }
            else if (cluster_id == ColorControl::Id)
            {
                handle_colour(attribute_id, val);
            }

            return ESP_OK;
        }

        esp_err_t identification_cb(identification::callback_type_t type,
                                    uint16_t endpoint_id,
                                    uint8_t effect_id,
                                    uint8_t /*effect_variant*/,
                                    void* /*priv_data*/)
        {
            ESP_LOGI(TAG,
                     "identify: endpoint %u, type %u, effect %u",
                     endpoint_id,
                     static_cast<unsigned>(type),
                     effect_id);
            return ESP_OK;
        }

        void event_cb(const ChipDeviceEvent* event, intptr_t /*arg*/)
        {
            switch (event->Type)
            {
            case chip::DeviceLayer::DeviceEventType::kCommissioningWindowOpened:
                ESP_LOGI(TAG, "commissioning window open, pair from the Google Home app");
                break;
            case chip::DeviceLayer::DeviceEventType::kCommissioningComplete:
                ESP_LOGI(TAG, "commissioning complete");
                break;
            case chip::DeviceLayer::DeviceEventType::kCommissioningSessionStopped:
                ESP_LOGI(TAG, "commissioning session stopped");
                break;
            case chip::DeviceLayer::DeviceEventType::kFailSafeTimerExpired:
                ESP_LOGW(TAG, "commissioning failed, fail safe timer expired");
                break;
            case chip::DeviceLayer::DeviceEventType::kFabricRemoved:
                ESP_LOGI(TAG, "fabric removed");
                break;
            case chip::DeviceLayer::DeviceEventType::kInterfaceIpAddressChanged:
                ESP_LOGI(TAG, "ip address changed");
                break;
            default:
                break;
            }
        }

        endpoint_t* create_endpoint(node_t* node)
        {
            uint16_t default_x = 0;
            uint16_t default_y = 0;
            rgb_to_xy16(LAMP_STATE::DEFAULT_RGB, &default_x, &default_y);

            extended_color_light::config_t config;
            config.on_off.on_off = LAMP_STATE::DEFAULT_ON;

            // Null start-up values mean "come back the way you were", which is
            // what a lamp should do after a power cut.
            config.on_off_lighting.start_up_on_off                                   = nullptr;
            config.level_control_lighting.start_up_current_level                     = nullptr;
            config.color_control_color_temperature.start_up_color_temperature_mireds = nullptr;

            config.level_control.current_level =
                brightness_to_level(LAMP_STATE::DEFAULT_BRIGHTNESS);

            // A non-null OnLevel snaps CurrentLevel back to it on every off to on
            // transition, which reads as the lamp forgetting its brightness.
            config.level_control.on_level = nullable<uint8_t>();

            const uint8_t xy_mode =
                static_cast<uint8_t>(ColorControl::ColorModeEnum::kCurrentXAndCurrentY);
            config.color_control.color_mode          = xy_mode;
            config.color_control.enhanced_color_mode = xy_mode;
            config.color_control.color_capabilities  = COLOUR_CAPABILITIES;
            config.color_control_xy.current_x        = default_x;
            config.color_control_xy.current_y        = default_y;

            config.color_control_color_temperature.color_temperature_mireds       = MIREDS_DEFAULT;
            config.color_control_color_temperature.color_temp_physical_min_mireds = MIREDS_MIN;
            config.color_control_color_temperature.color_temp_physical_max_mireds = MIREDS_MAX;
            config.color_control_color_temperature.couple_color_temp_to_level_min_mireds =
                MIREDS_MIN;

            endpoint_t* endpoint =
                extended_color_light::create(node, &config, ENDPOINT_FLAG_NONE, nullptr);
            if (!endpoint)
            {
                return nullptr;
            }

            // The device type brings xy and colour temperature but not hue and
            // saturation, and Google Home's voice colours want hue and saturation.
            if (cluster_t* colour = cluster::get(endpoint::get_id(endpoint), ColorControl::Id))
            {
                cluster::color_control::feature::hue_saturation::config_t hue_sat;
                rgb_to_hue_sat(
                    LAMP_STATE::DEFAULT_RGB, &hue_sat.current_hue, &hue_sat.current_saturation);
                if (cluster::color_control::feature::hue_saturation::add(colour, &hue_sat)
                    != ESP_OK)
                {
                    ESP_LOGW(TAG, "hue and saturation unavailable, voice colours may not work");
                }
            }
            else
            {
                ESP_LOGW(TAG, "no colour control cluster, colour control unavailable");
            }

            return endpoint;
        }

        // One dimmable light per channel: on/off plus a level, no colour of its own.
        endpoint_t* create_channel_endpoint(node_t* node)
        {
            dimmable_light::config_t config;
            config.on_off.on_off                                 = LAMP_STATE::DEFAULT_CHANNEL_ON;
            config.on_off_lighting.start_up_on_off               = nullptr;
            config.level_control_lighting.start_up_current_level = nullptr;
            config.level_control.current_level =
                brightness_to_level(LAMP_STATE::DEFAULT_CHANNEL_LEVEL);
            config.level_control.on_level = nullable<uint8_t>();

            return dimmable_light::create(node, &config, ENDPOINT_FLAG_NONE, nullptr);
        }

        // The attribute store is where lamp state persists: the CHIP stack writes
        // these to NVS and restores them before the endpoint comes up. Read them
        // back once and the lamp returns to the setting it had.
        void restore_state()
        {
            LAMP_STATE::Snapshot state = LAMP_STATE::get();
            esp_matter_attr_val_t val  = esp_matter_invalid(nullptr);

            if (read_attribute(_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id, &val))
            {
                state.on = val.val.b;
            }
            if (read_attribute(_endpoint_id,
                               LevelControl::Id,
                               LevelControl::Attributes::CurrentLevel::Id,
                               &val)
                && val.val.u8 != LEVEL_NULL)
            {
                state.brightness = level_to_brightness(val.val.u8);
            }

            uint8_t mode = static_cast<uint8_t>(ColorControl::ColorModeEnum::kCurrentXAndCurrentY);
            if (read_attribute(
                    _endpoint_id, ColorControl::Id, ColorControl::Attributes::ColorMode::Id, &val))
            {
                mode = val.val.u8;
            }

            if (mode == static_cast<uint8_t>(ColorControl::ColorModeEnum::kColorTemperatureMireds))
            {
                if (read_attribute(_endpoint_id,
                                   ColorControl::Id,
                                   ColorControl::Attributes::ColorTemperatureMireds::Id,
                                   &val))
                {
                    state.rgb = mireds_to_rgb(val.val.u16);
                }
            }
            else if (mode
                     == static_cast<uint8_t>(
                         ColorControl::ColorModeEnum::kCurrentHueAndCurrentSaturation))
            {
                uint8_t hue = 0;
                uint8_t sat = 0;
                if (read_attribute(_endpoint_id,
                                   ColorControl::Id,
                                   ColorControl::Attributes::CurrentHue::Id,
                                   &val))
                {
                    hue = val.val.u8;
                }
                if (read_attribute(_endpoint_id,
                                   ColorControl::Id,
                                   ColorControl::Attributes::CurrentSaturation::Id,
                                   &val))
                {
                    sat = val.val.u8;
                }
                state.rgb = hue_sat_to_rgb(hue, sat);
            }
            else
            {
                uint16_t x = 0;
                uint16_t y = 0;
                if (read_attribute(_endpoint_id,
                                   ColorControl::Id,
                                   ColorControl::Attributes::CurrentX::Id,
                                   &val))
                {
                    x = val.val.u16;
                }
                if (read_attribute(_endpoint_id,
                                   ColorControl::Id,
                                   ColorControl::Attributes::CurrentY::Id,
                                   &val))
                {
                    y = val.val.u16;
                }
                state.rgb = xy16_to_rgb(x, y);
            }

            for (size_t i = 0; i < _channel_endpoint.size(); ++i)
            {
                const uint16_t endpoint = _channel_endpoint[i];
                if (endpoint == 0)
                {
                    continue;
                }
                if (read_attribute(endpoint, OnOff::Id, OnOff::Attributes::OnOff::Id, &val))
                {
                    state.channel_on[i] = val.val.b;
                }
                if (read_attribute(endpoint,
                                   LevelControl::Id,
                                   LevelControl::Attributes::CurrentLevel::Id,
                                   &val)
                    && val.val.u8 != LEVEL_NULL)
                {
                    state.channel_level[i] = level_to_brightness(val.val.u8);
                }
            }

            LAMP_STATE::set(state);
            ESP_LOGI(TAG,
                     "restored: %s, brightness %u, colour #%06" PRIx32,
                     state.on ? "on" : "off",
                     state.brightness,
                     state.rgb);
            for (size_t i = 0; i < _channel_endpoint.size(); ++i)
            {
                ESP_LOGI(TAG,
                         "restored %s channel: %s at level %u",
                         LAMP_STATE::channel_name(CHANNELS[i]),
                         state.channel_on[i] ? "on" : "off",
                         state.channel_level[i]);
            }
        }

    }  // namespace

    std::expected<void, MATTER_ERRORS> start()
    {
        // esp-matter logs a banner line per attribute write. Mirroring touches a
        // dozen attributes, which at 115200 baud is over a tenth of a second of
        // blocked console. Turn it back up with esp_log_level_set when debugging
        // what a controller is actually writing.
        esp_log_level_set("esp_matter_attribute", ESP_LOG_WARN);

        node::config_t node_config;
        node_t* node = node::create(&node_config, attribute_update_cb, identification_cb);
        if (!node)
        {
            return std::unexpected(MATTER_ERRORS::NODE_CREATE_FAILED);
        }

        endpoint_t* endpoint = create_endpoint(node);
        if (!endpoint)
        {
            return std::unexpected(MATTER_ERRORS::ENDPOINT_CREATE_FAILED);
        }
        _endpoint_id = endpoint::get_id(endpoint);
        ESP_LOGI(TAG, "colour light on endpoint %u", _endpoint_id);

        // A brightness slider or a colour wheel fires a write per tick. Deferred
        // persistence keeps that off the flash.
        defer_persistence(
            _endpoint_id, LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id);
        defer_persistence(_endpoint_id, ColorControl::Id, ColorControl::Attributes::CurrentX::Id);
        defer_persistence(_endpoint_id, ColorControl::Id, ColorControl::Attributes::CurrentY::Id);
        defer_persistence(_endpoint_id, ColorControl::Id, ColorControl::Attributes::CurrentHue::Id);
        defer_persistence(
            _endpoint_id, ColorControl::Id, ColorControl::Attributes::CurrentSaturation::Id);
        defer_persistence(
            _endpoint_id, ColorControl::Id, ColorControl::Attributes::ColorTemperatureMireds::Id);

        for (size_t i = 0; i < _channel_endpoint.size(); ++i)
        {
            endpoint_t* channel = create_channel_endpoint(node);
            if (!channel)
            {
                ESP_LOGE(TAG,
                         "could not create the %s channel endpoint",
                         LAMP_STATE::channel_name(CHANNELS[i]));
                return std::unexpected(MATTER_ERRORS::ENDPOINT_CREATE_FAILED);
            }
            _channel_endpoint[i] = endpoint::get_id(channel);
            defer_persistence(
                _channel_endpoint[i], LevelControl::Id, LevelControl::Attributes::CurrentLevel::Id);
            ESP_LOGI(TAG,
                     "%s channel on endpoint %u",
                     LAMP_STATE::channel_name(CHANNELS[i]),
                     _channel_endpoint[i]);
        }

        if (esp_err_t err = esp_matter::start(event_cb); err != ESP_OK)
        {
            ESP_LOGE(TAG, "matter start: %s", esp_err_to_name(err));
            _endpoint_id      = 0;
            _channel_endpoint = {};
            return std::unexpected(MATTER_ERRORS::START_FAILED);
        }

        restore_state();

#if CONFIG_ENABLE_CHIP_SHELL
        // The console itself is started by LAMP_CONSOLE, once the lamp commands
        // are registered alongside these.
        esp_matter::console::diagnostics_register_commands();
        esp_matter::console::wifi_register_commands();
        esp_matter::console::factoryreset_register_commands();
#endif

        ESP_LOGI(TAG, "matter up on endpoint %u", _endpoint_id);
        return {};
    }

    void report_state()
    {
        if (_endpoint_id == 0)
        {
            return;
        }

        const LAMP_STATE::Snapshot state = LAMP_STATE::get();

        uint16_t x  = 0;
        uint16_t y  = 0;
        uint8_t hue = 0;
        uint8_t sat = 0;
        rgb_to_xy16(state.rgb, &x, &y);
        rgb_to_hue_sat(state.rgb, &hue, &sat);

        write_attribute(
            _endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id, esp_matter_bool(state.on));
        write_attribute(
            _endpoint_id,
            LevelControl::Id,
            LevelControl::Attributes::CurrentLevel::Id,
            esp_matter_nullable_uint8(nullable<uint8_t>(brightness_to_level(state.brightness))));

        // Both colour encodings go out and ColorMode is left alone. Whichever one
        // the controller is reading, it sees the colour the lamp is showing.
        write_attribute(_endpoint_id,
                        ColorControl::Id,
                        ColorControl::Attributes::CurrentX::Id,
                        esp_matter_uint16(x));
        write_attribute(_endpoint_id,
                        ColorControl::Id,
                        ColorControl::Attributes::CurrentY::Id,
                        esp_matter_uint16(y));
        write_attribute(_endpoint_id,
                        ColorControl::Id,
                        ColorControl::Attributes::CurrentHue::Id,
                        esp_matter_uint8(hue));
        write_attribute(_endpoint_id,
                        ColorControl::Id,
                        ColorControl::Attributes::CurrentSaturation::Id,
                        esp_matter_uint8(sat));

        for (size_t i = 0; i < _channel_endpoint.size(); ++i)
        {
            const uint16_t endpoint = _channel_endpoint[i];
            if (endpoint == 0)
            {
                continue;
            }
            write_attribute(endpoint,
                            OnOff::Id,
                            OnOff::Attributes::OnOff::Id,
                            esp_matter_bool(state.channel_on[i]));
            write_attribute(endpoint,
                            LevelControl::Id,
                            LevelControl::Attributes::CurrentLevel::Id,
                            esp_matter_nullable_uint8(
                                nullable<uint8_t>(brightness_to_level(state.channel_level[i]))));
        }
    }

    const char* error_to_string(MATTER_ERRORS err)
    {
        switch (err)
        {
        case MATTER_ERRORS::NODE_CREATE_FAILED:
            return "could not create the Matter node";
        case MATTER_ERRORS::ENDPOINT_CREATE_FAILED:
            return "could not create the colour light endpoint";
        case MATTER_ERRORS::START_FAILED:
            return "the Matter stack did not start";
        }
        return "unknown";
    }

}  // namespace MATTER_HANDLER
