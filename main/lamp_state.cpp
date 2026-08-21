#include "lamp_state.hpp"

#include <atomic>
#include <mutex>

namespace LAMP_STATE
{

    namespace
    {

        constexpr std::array<LED_DRIVER::Channel, CHANNEL_COUNT> CHANNELS = {
            LED_DRIVER::Channel::RED,
            LED_DRIVER::Channel::GREEN,
            LED_DRIVER::Channel::BLUE,
        };

        constexpr std::array<const char*, CHANNEL_COUNT> CHANNEL_NAMES = {"red", "green", "blue"};

        std::atomic<bool> _on            = DEFAULT_ON;
        std::atomic<uint8_t> _brightness = DEFAULT_BRIGHTNESS;
        std::atomic<uint32_t> _rgb       = DEFAULT_RGB;

        std::array<std::atomic<bool>, CHANNEL_COUNT> _channel_on = {
            DEFAULT_CHANNEL_ON,
            DEFAULT_CHANNEL_ON,
            DEFAULT_CHANNEL_ON,
        };
        std::array<std::atomic<uint8_t>, CHANNEL_COUNT> _channel_level = {
            DEFAULT_CHANNEL_LEVEL,
            DEFAULT_CHANNEL_LEVEL,
            DEFAULT_CHANNEL_LEVEL,
        };

        // Serialises a change and the driver writes that follow it. The fields
        // are atomic so a reader never sees a torn value, but without this two
        // callers can interleave and leave the driver showing half of each.
        std::mutex _render_lock;

        size_t index_of(LED_DRIVER::Channel channel)
        {
            return static_cast<size_t>(channel);
        }

        // Off keeps the brightness and drives the channels dark, so turning the
        // lamp back on returns to the setting it had. A channel that is off is
        // the same idea one level down.
        void render()
        {
            const uint32_t rgb = _rgb.load();
            LED_DRIVER::set_rgb((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);

            for (size_t i = 0; i < CHANNEL_COUNT; ++i)
            {
                const uint8_t gain = _channel_on[i].load() ? _channel_level[i].load() : 0;
                LED_DRIVER::set_channel_gain(CHANNELS[i], gain);
            }

            LED_DRIVER::set_brightness(_on.load() ? _brightness.load() : 0);
        }

    }  // namespace

    void set_on(bool on)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _on = on;
        render();
    }

    void set_brightness(uint8_t brightness)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _brightness = brightness;
        render();
    }

    void set_rgb(uint32_t rgb)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _rgb = rgb & 0xFFFFFF;
        render();
    }

    void set_channel_on(LED_DRIVER::Channel channel, bool on)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _channel_on[index_of(channel)] = on;
        render();
    }

    void set_channel_level(LED_DRIVER::Channel channel, uint8_t level)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _channel_level[index_of(channel)] = level;
        render();
    }

    void set(const Snapshot& state)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _on         = state.on;
        _brightness = state.brightness;
        _rgb        = state.rgb & 0xFFFFFF;
        for (size_t i = 0; i < CHANNEL_COUNT; ++i)
        {
            _channel_on[i]    = state.channel_on[i];
            _channel_level[i] = state.channel_level[i];
        }
        render();
    }

    Snapshot get()
    {
        Snapshot state = {
            .on            = _on.load(),
            .brightness    = _brightness.load(),
            .rgb           = _rgb.load(),
            .channel_on    = {},
            .channel_level = {},
        };
        for (size_t i = 0; i < CHANNEL_COUNT; ++i)
        {
            state.channel_on[i]    = _channel_on[i].load();
            state.channel_level[i] = _channel_level[i].load();
        }
        return state;
    }

    void apply()
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        render();
    }

    const char* channel_name(LED_DRIVER::Channel channel)
    {
        return CHANNEL_NAMES[index_of(channel)];
    }

}  // namespace LAMP_STATE
