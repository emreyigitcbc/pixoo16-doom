# pixoo16-doom

**A bare-metal 16×16 fixed-point raycasting DOOM engine running natively on the Divoom Pixoo 16×16 (`GD32F130F4P6TR`)—flashed and played wirelessly over Bluetooth LE.**

Built on top of **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)** (`AK1052EN048` `WOTA v1.3` + `GD32F130` 4 KB one-way UART bootloader).

> [!CAUTION]
> Flashing custom firmware carries a risk of bricking your device. You are solely responsible for any damage. Make sure you have already installed the `GD32F130` 4 KB UART bootloader and `WOTA v1.3` from `pixoo16-plus` before flashing wirelessly.

---

## Features

- **Q8.8 fixed-point raycaster** — zero floating-point, zero `libm`, zero heap allocation.
- **Tiny footprint** — **`4,936` bytes Flash** (40% of 12 KB app slot) and **`876` bytes SRAM** (21% of 4 KB).
- **E1M1 Hangar-inspired 16×16 map** with 4 wall materials (tech grey-blue, brown brick, mossy stone, red exit trim), side shading, and distance fog.
- **Depth-buffered (Z-buffer) Imp/Demon enemies** that patrol, flash white on hit, trigger green/red screen tint feedback, and respawn.
- **First-person shotgun viewmodel** with walking bob and bright muzzle flash.
- **Autonomous attract/demo AI** — starts playing immediately on boot even without a PC connected, and switches to manual mode on the first key press.
- **Wireless bootloader recovery (`CMD 0xFE`)** — switch back to any other `GD32F130` firmware over Bluetooth at any time.

## Requirements

- Divoom Pixoo 16×16 unlocked with **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)** (`WOTA v1.2+` on `AK1052EN048` and the 4 KB UART bootloader on `GD32F130F4P6TR`).
- `arm-none-eabi-gcc` (xPack) to build from source.
- Python 3 + `bleak` to flash and play wirelessly.

## Build

```powershell
# Windows (PowerShell)
.\build.ps1
# Output: build\pixoo16_doom.bin (~4.9 KB)
```

## Flash Wirelessly over Bluetooth LE

Using the wireless flasher from `pixoo16-plus`:

```bash
python ../pixoo16-firmware/tools/bt_ota/pixoo_gd32_wireless_flash.py build/pixoo16_doom.bin
```

## Play over Bluetooth LE

```bash
python tools/doom_controller.py
```

| Key | Action |
| :--- | :--- |
| `W` / `S` | Move forward / backward |
| `A` / `D` | Turn left / right |
| `Space` | Fire shotgun |
| `M` | Toggle demo / manual mode |
| `R` | Reset level |
| `Q` / `Esc` | Quit controller |

## Protocol (`USART0_RX` `PA10` @ `230400` 8N1)

| `CMD` | Payload | Purpose |
| :--- | :--- | :--- |
| `0x01` | `brightness:u8` (0..100) | Set matrix brightness |
| `0x02` | `power:u8` (0/1) | Display power on/off |
| `0x20` | `buttons:u8` | Bitmask: `0x01`=FWD, `0x02`=BACK, `0x04`=LEFT, `0x08`=RIGHT, `0x10`=FIRE, `0x20`=DEMO, `0x40`=RESET |
| `0xFE` | `A5 5A DE AD` | Reboot into 4 KB UART bootloader |

## License

MIT License — see [LICENSE](LICENSE).
