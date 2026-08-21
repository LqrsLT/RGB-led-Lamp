#include "lamp_state.hpp"

#include "led_driver.hpp"

#include <atomic>
#include <mutex>

namespace LAMP_STATE
{

    namespace
    {

        std::atomic<bool> _on            = DEFAULT_ON;
        std::atomic<uint8_t> _brightness = DEFAULT_BRIGHTNESS;
        std::atomic<uint32_t> _rgb       = DEFAULT_RGB;

        // Serialises a change and the driver writes that follow it. The fields
        // are atomic so a reader never sees a torn value, but without this two
        // callers can interleave and leave the driver showing half of each.
        std::mutex _render_lock;

        // Off keeps the brightness and drives the channels dark, so turning the
        // lamp back on returns to the setting it had.
        void render()
        {
            const uint32_t rgb = _rgb.load();
            LED_DRIVER::set_rgb((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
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

    void set(const Snapshot& state)
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        _on         = state.on;
        _brightness = state.brightness;
        _rgb        = state.rgb & 0xFFFFFF;
        render();
    }

    Snapshot get()
    {
        return Snapshot{
            .on         = _on.load(),
            .brightness = _brightness.load(),
            .rgb        = _rgb.load(),
        };
    }

    void apply()
    {
        const std::lock_guard<std::mutex> guard(_render_lock);
        render();
    }

}  // namespace LAMP_STATE
