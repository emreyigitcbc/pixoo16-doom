# pixoo16-doom

**A bare-metal 16×16 fixed-point raycasting DOOM engine running natively on the Divoom Pixoo 16×16 (`GD32F130F4P6TR`)—flashed and played wirelessly over Bluetooth LE.**

Built on top of **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)**, which unlocks full unrestricted wireless access to both the `AK1052EN048` Bluetooth SoC (`WOTA v1.3`) and the `GD32F130F4P6TR` LED matrix MCU (4 KB one-way UART bootloader).

> [!CAUTION]
> **Disclaimer / Brick Risk:** Flashing custom firmware carries a risk of damaging or bricking your device. You are solely responsible for any damage. Make sure your Pixoo 16×16 is already unlocked with **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)** (`WOTA v1.2+` on `AK1052EN048` and the 4 KB UART bootloader on `GD32F130F4P6TR`) before flashing wirelessly.

---

## How It Works

```mermaid
flowchart LR
    PC["PC Keyboard<br/>(tools/doom_controller.py)"] -- "BLE (FE EF AA 55)<br/>WOTA CMD 0xE5" --> AK["AK1052EN048<br/>(WOTA v1.3)"]
    AK -- "USART0_RX PA10<br/>230400 8N1 (CMD 0x20)" --> GD["GD32F130F4P6TR<br/>(PixooDOOM Engine)"]
    GD -- "1/16 Multiplexing<br/>3x SM16380SC + 2x SM5166PF" --> LED["16x16 RGB<br/>LED Matrix"]
```

- **Engine:** Pure C99, **Q8.8 fixed-point raycaster** (zero floating-point, zero `libm`, zero dynamic memory allocation).
- **Footprint:** **`4,936` bytes Flash** (40% of the 12 KB app slot at `0x08001000..0x08003FFF`) and **`876` bytes SRAM** (21% of 4 KB).
- **Visuals:** E1M1 Hangar-inspired 16×16 tile map with 4 wall materials (tech grey-blue, brown brick, mossy stone, red exit trim), side shading, distance fog, Z-buffered patrolling Imp/Demon enemies, hit/kill/hurt screen flashes, and a bobbing shotgun viewmodel with muzzle flash.
- **Attract / Demo Mode:** Automatically plays on boot with no PC connected; pressing any control key switches cleanly to manual play.
- **Safe Recovery:** `CMD 0xFE [A5 5A DE AD]` jumps back into the [pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus) 4 KB UART bootloader so you can always reflash another firmware over Bluetooth.

---

## Repository Structure

```text
pixoo16-doom/
├── src/
│   ├── main.c             # SysTick (~16.6 FPS loop), FWDGT watchdog, init
│   ├── doom.h             # Input bitmask definitions & engine API
│   ├── doom.c             # Q8.8 fixed-point raycaster, AI, sprites, shotgun
│   ├── uart_input.h       # UART input driver interface
│   ├── uart_input.c       # USART0_RX (PA10, 230400 8N1) CMD 0x20 / 0xFE parser
│   ├── matrix.h           # 16x16 RGB framebuffer API
│   ├── matrix.c           # SM16380SC + SM5166PF 1/16 scan driver (from pixoo16-plus)
│   ├── gd32f130.h         # Bare-metal GD32F130F4P6TR register definitions
│   └── startup.c          # Vector table & 72 MHz PLL setup (VTOR = 0x08001000)
├── tools/
│   └── doom_controller.py # Interactive BLE WASD + Space controller (WOTA CMD 0xE5)
├── build.ps1              # Windows PowerShell build script (arm-none-eabi-gcc)
├── gd32f130f4.ld          # Linker script (12 KB app Flash @ 0x08001000)
├── LICENSE                # MIT License
└── README.md              # Documentation
```

---

## Prerequisites

1. A Divoom Pixoo 16×16 unlocked with **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)** (recommended: `WOTA v1.3` on `AK1052EN048` + 4 KB UART bootloader on `GD32F130F4P6TR`).
2. `xPack arm-none-eabi-gcc` (only required if building from source).
3. Python 3.10+ with `bleak`:
   ```bash
   pip install bleak
   ```

---

## Quick Start

### 1. Build from Source

```powershell
# Windows (PowerShell)
.\build.ps1
# Output: build\pixoo16_doom.bin (4,936 bytes)
```

### 2. Flash Wirelessly over Bluetooth LE

Use `pixoo_gd32_wireless_flash.py` from **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)**:

```bash
python ../pixoo16-firmware/tools/bt_ota/pixoo_gd32_wireless_flash.py build/pixoo16_doom.bin
```

The image is streamed over BLE → `AK1052` `WOTA CMD 0xE5` → `GD32F130` `PA10` UART in ~14 seconds and verified with IEEE **CRC32** before rebooting into the game.

### 3. Play Wirelessly over Bluetooth LE

```bash
python tools/doom_controller.py
```

If your Pixoo uses a custom Bluetooth name that doesn't contain `pixoo`, `pixo`, or `divoom`, pass its MAC address explicitly:

```bash
python tools/doom_controller.py --address XX:XX:XX:XX:XX:XX
```

| Key | Action |
| :--- | :--- |
| `W` / `S` | Move forward / backward |
| `A` / `D` | Turn left / right |
| `Space` | Fire shotgun |
| `M` | Toggle autonomous demo / manual mode |
| `R` | Reset level |
| `Q` / `Esc` | Quit controller |

> **Tip:** To keep the Pixoo from powering itself off during long sessions, you can disable the stock auto-power-off timer persistently using `WOTA v1.3` from `pixoo16-plus`:
> ```bash
> python ../pixoo16-firmware/tools/bt_ota/pixoo_wireless_cli.py call 0x002211AD 0
> ```

---

## UART Protocol Reference (`PA10`, `230400` 8N1)

Packet frame: `[0xAA] [LEN_LO] [LEN_HI] [CMD] [PAYLOAD (LEN bytes)] [0xBB]`

| `CMD` | Payload | Purpose |
| :--- | :--- | :--- |
| `0x01` | `brightness:u8` (`0..100`) | Set LED matrix brightness |
| `0x02` | `power:u8` (`0` / `1`) | Display power off / on |
| `0x20` | `buttons:u8` | Input bitmask: `0x01`=FWD, `0x02`=BACK, `0x04`=LEFT, `0x08`=RIGHT, `0x10`=FIRE, `0x20`=DEMO, `0x40`=RESET |
| `0xFE` | `A5 5A DE AD` | Reboot into `pixoo16-plus` 4 KB UART bootloader |

---

## Credits & Related Projects

- **[pixoo16-plus](https://github.com/emreyigitcbc/pixoo16-plus)** — Hardware reverse engineering, sanitized firmware dumps, `WOTA v1.3` wireless management toolkit, and the `GD32F130` one-way UART bootloader that makes wireless DOOM flashing and input possible.

## License

MIT License — see [LICENSE](LICENSE).
