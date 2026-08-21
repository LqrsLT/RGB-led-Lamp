# ESP-IDF / FreeRTOS rules

## I1. Verify the API exists

Before writing `esp_*_foo()`, confirm it exists in *this* IDF version:
```bash
grep -rn "esp_xxx_foo" /home/lqrslt/esp-idf-v5.5.4/components/
grep -rn "esp_xxx_foo" managed_components/
```

Same for Matter: the API surface lives in `/home/lqrslt/esp-matter/components/` and
`/home/lqrslt/esp-matter/connectedhomeip/connectedhomeip/src/`. esp-matter moves fast
and its examples on the web are often a year out of date, so read the local checkout,
not a blog post.

## I2. Drivers

- PWM goes through `driver/ledc.h` (component `esp_driver_ledc`). One timer, three
  channels, so the colour channels never tear against each other.
- Use the **new I2C master driver** (`driver/i2c_master.h`), not the legacy `driver/i2c.h`.
- For GPIO, prefer the typed `gpio_config_t` API over raw register writes.

## I3. Tasks

- `xTaskCreatePinnedToCore` — always pin unless you have a reason not to. Default to
  `APP_CPU_NUM` for app logic, `PRO_CPU_NUM` for IDF/wifi.
- Matter runs its own CHIP task. Never touch the attribute store from another task
  without `lock::ScopedChipStackLock`.
- Never `vTaskDelay(0)` — use `taskYIELD()` if you want to yield. Use
  `vTaskDelay(pdMS_TO_TICKS(ms))` for waits.
- No blocking calls inside ISRs. ISR-safe variants end in `FromISR`.

## I4. Synchronization

- Cross-task signaling → `EventGroup` or `Queue`, not globals + busy-wait.
- Lamp state shared between the Matter callback and the render loop → `std::atomic`,
  not `volatile`.

## I5. Kconfig

- New tunables → `main/Kconfig.projbuild`, not hardcoded. Pins especially: the hardware
  is not built yet and the pinout will change.
- A Kconfig `bool` that is off is **not defined at all**. `CONFIG_FOO ? a : b` in C++ is
  a compile error, not a false. Read it with `#if` and hoist it into a `constexpr bool`.
- Wi-Fi credentials do **not** belong in Kconfig here. Matter commissioning provisions
  the network over BLE and stores it itself.

## I6. Component registration

```cmake
# components/foo/CMakeLists.txt
idf_component_register(
    SRCS "foo.cpp"
    INCLUDE_DIRS "include"
    REQUIRES "esp_driver_ledc"     # public deps, types appear in the header
    PRIV_REQUIRES "other"          # private deps, used only in the .cpp
)
```

When `main/` uses a new component, add it to `main/CMakeLists.txt`'s `reqs` list.

## I7. Partition table

`partitions.csv` is the esp-matter light layout, sized for Matter plus dual OTA in 4 MB,
and it needs `CONFIG_PARTITION_TABLE_OFFSET=0xC000`. It is set from day one so that
switching Matter on does not force a repartition. Do not edit it without a reason and
a note in `.claude/docs/known-issues.md` — a layout change means a full erase + reflash
and loses the Matter fabric.

## I8. Hardware target

ESP32-S3, 4 MB flash assumed. The lamp itself is **not built yet** — see
`.claude/docs/hardware.md` and `.claude/dev/active/hardware-design/PLAN.md`. Until the
board exists:

- Every pin number comes from Kconfig. No pin literals in a function body.
- Nothing may hard-fail at boot because a peripheral is missing. Log and degrade.
- Do not assume a specific dev board's pinout, LED count, or supply.
