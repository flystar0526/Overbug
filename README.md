<div align="center">

<img src="docs/images/cover.jpg" alt="Overbug — Cooperative PCB Assembly Game" width="100%" />

# Overbug

**A cooperative multiplayer PCB assembly game for up to 4 players — playable with keyboards or a Raspberry Pi 2x3 GPIO hardware keypad.**

[![CI](https://github.com/flystar0526/Overbug/actions/workflows/ci.yml/badge.svg)](https://github.com/flystar0526/Overbug/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](LICENSE)
![C11](https://img.shields.io/badge/C-C11-00599C?logo=c&logoColor=white)
![Python 3.10+](https://img.shields.io/badge/Python-3.10%2B-3776AB?logo=python&logoColor=white)
![uv](https://img.shields.io/badge/uv-managed-DE5FE9?logo=uv&logoColor=white)
![Linux Kernel](https://img.shields.io/badge/Linux%20Kernel-rpi--6.1.y-FCC624?logo=linux&logoColor=black)
![Raspberry Pi](https://img.shields.io/badge/Raspberry%20Pi-3B%2B%20arm64-A22846?logo=raspberrypi&logoColor=white)

</div>

---

## Gameplay

Work together across a bustling electronics factory floor to fulfill incoming **Orders** before the 3-minute **Round** timer runs out:

1. **Grab a raw Board** from the **Intake (`IN`)** station and place it on a **Welder**.
2. **Collect Materials** from the **Resistor (`R`)**, **Capacitor (`C`)**, and **Inductor (`L`)** bins and load them onto the Welder.
3. **Hold `SOLDER`** next to an active Welder for 2 seconds to attach each Component, or hold `SOLDER` while moving away from a Welder to **Dash** using **Stamina**.
4. **Inspect the Board** at a **Verifier** (4 seconds automatic check). Boards matching an open Order become `passed` and lock that Order; unmatched Boards become `failed` and must be discarded at the **Trash (`RECYCLE`)** station.
5. **Deliver passed Boards** to the **Shipping (`OUT`)** dock to score points (`10 + 5 × components`) and unlock the next Order.
6. When the Round ends, hold **`ACTION + SOLDER`** to start a fresh Round.

### Screenshots

<table>
  <tr>
    <td width="50%">
      <img src="docs/images/gameplay-active.png" alt="Active multiplayer production, Welder progress, and Dash HUD" />
      <p align="center"><em>Active 3-player production: live Welder progress, golden Dash halo &amp; Stamina bar, and Order queue</em></p>
    </td>
    <td width="50%">
      <img src="docs/images/gameplay-gameover.png" alt="Game Over summary and Round restart prompt" />
      <p align="center"><em>Round summary overlay with final score, shipped Boards, recycled items, and restart prompt</em></p>
    </td>
  </tr>
</table>

---

## Controls

### Multi-Player Keyboard Controller (`overbug-controller`)

| Player | Move (Up / Left / Down / Right) | `ACTION` (Pick / Place / Ship) | `SOLDER` (Advance Welder / Dash) |
| :--- | :---: | :---: | :---: |
| **Player 1** | `W` / `A` / `S` / `D` | `Space` | `Left Shift` |
| **Player 2** | `↑` / `←` / `↓` / `→` | `Right Ctrl` | `Right Shift` |
| **Player 3** | `I` / `J` / `K` / `L` | `O` | `P` |
| **Player 4** | `8` / `4` / `5` / `6` | `0` | `7` |

- Press `Esc` or close the window to quit (`overbug-display` and `overbug-controller`).
- Hold **`ACTION + SOLDER`** on any controller when time expires to start the next Round.

### Raspberry Pi 2x3 GPIO Keypad (`overbug_buttons.ko`)

Wire 2 rows and 3 columns of a 4x4 keypad to **Rows** `BCM 4, 17` and **Columns** `BCM 5, 6, 13` (configurable via `rows=` / `cols=`) with external 10 kΩ pull-up resistors to `3.3V`:

<p align="center">
  <img src="docs/images/keypad-wiring.svg" alt="Raspberry Pi 3B+ to 4x4 membrane keypad breadboard wiring diagram with three 10 kOhm pull-up resistors" width="100%" />
</p>

| | Col 1 (`BCM 5`, Pin 29) | Col 2 (`BCM 6`, Pin 31) | Col 3 (`BCM 13`, Pin 33) |
| :--- | :---: | :---: | :---: |
| **Row 1 (`BCM 4`, Pin 7)** | `LEFT` | `UP` | `RIGHT` |
| **Row 2 (`BCM 17`, Pin 11)** | `ACTION` | `DOWN` | `SOLDER` |

---

## Quick Start

### Prerequisites

- **Host (Linux)**: `gcc`, `make`, `clang-format`, and [`uv`](https://docs.astral.sh/uv/) (Python 3.10+)
- **Raspberry Pi Cross-Compilation (optional)**: `aarch64-linux-gnu-gcc` and the official Raspberry Pi [`rpi-6.1.y` Linux kernel source](https://github.com/raspberrypi/linux/tree/rpi-6.1.y)

### Build, Test & Format

```bash
# Install Python dependencies and optional git pre-commit hook
uv sync --project client
make install-hooks

# Build C binaries (build/overbug-server and build/overbug-reader)
make build

# Run C unit tests + Python unit & live UDP integration tests
make test

# Run C unit tests under AddressSanitizer + UndefinedBehaviorSanitizer
make test-san

# Check C formatting (clang-format) and Python lint/format/types (ruff + mypy)
make check

# Auto-format all C and Python files
make format

# Remove build outputs
make clean
```

> **Headless CI / testing**: set `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy` before running `make test`.

### Run Locally (Keyboard Mode)

Open three terminals from the repository root:

```bash
# 1. Start the authoritative game server (1..4 players, optional CPU pinning)
./build/overbug-server --players 2 --input-port 17666 --display-host 127.0.0.1 --display-port 17667

# 2. Launch the display client
uv run --project client overbug-display --host 0.0.0.0 --port 17667

# 3. Launch the multi-player keyboard controller
uv run --project client overbug-controller --server 127.0.0.1 --port 17666 --players 1,2
```

- Pin the server threads to dedicated cores with `--cpus <CPU>` (shared) or `--cpus <GAME_CPU>,<TX_CPU>` (separate).
- On WSL2 mirrored networking where `127.0.0.1` drops UDP datagrams larger than 1472 bytes, pass `--display-host 127.0.0.2` to `overbug-server` and `--host 127.0.0.2` to `overbug-display`.

---

## Raspberry Pi Setup

### 1. Cross-Compile the Minimal Kernel & Keypad Driver

Clone the official [`raspberrypi/linux`](https://github.com/raspberrypi/linux/tree/rpi-6.1.y) `rpi-6.1.y` branch and point `KDIR` at it:

```bash
# Fetch the Raspberry Pi 6.1 kernel source (shallow clone)
git clone --depth=1 -b rpi-6.1.y https://github.com/raspberrypi/linux.git /path/to/linux-rpi-6.1

# Build the minimal arm64 kernel image and modules (6.1.x-overbug)
make kernel KDIR=/path/to/linux-rpi-6.1

# Build the 2x3 GPIO keypad kernel module (driver/overbug_buttons.ko)
make driver KDIR=/path/to/linux-rpi-6.1
```

Install `Image` to `/boot/firmware/kernel8-overbug.img` (and set `kernel=kernel8-overbug.img` in `/boot/firmware/config.txt`), install the matching modules into `/lib/modules/`, and reboot the Raspberry Pi.

### 2. Build & Transfer the Keypad Reader (`overbug-reader`)

Build natively on the Raspberry Pi:

```bash
make build/overbug-reader
```

Or cross-compile a standalone static arm64 binary on your Linux host (avoids glibc version mismatches across distributions) and copy both the driver and reader to the Raspberry Pi via `scp`:

```bash
# Cross-compile static arm64 reader
make BUILD_DIR=build-arm64 CC=aarch64-linux-gnu-gcc READER_LDFLAGS=-static build-arm64/overbug-reader

# Copy driver and reader binary to the Raspberry Pi
scp driver/overbug_buttons.ko build-arm64/overbug-reader <PI_USER>@<PI_IP>:~/
```

### 3. Load the Driver & Play

On the Raspberry Pi:

```bash
# Load the keypad driver (optional parameters: rows=4,17 cols=5,6,13 idle_ms=5000)
sudo insmod ~/overbug_buttons.ko

# Forward keypad state to the host running overbug-server
~/overbug-reader --server <SERVER_IP> --port 17666 --player 1 --hz 60
```

Mix hardware and keyboard players freely by assigning the remaining player IDs on your PC (for example, `uv run --project client overbug-controller --server 127.0.0.1 --players 2,3`).

---

## Documentation

- [GLOSSARY.md](GLOSSARY.md) — Canonical domain terminology
- [CODING_STANDARDS.md](CODING_STANDARDS.md) — C and Python style, control-flow, and PR conventions
- [docs/adr/](docs/adr/) — Architectural decision records

---

## License

Licensed under the [MIT + No Capture License (MITNC-1.1)](LICENSE), except the Linux kernel module in [`driver/`](driver/) which remains under `GPL-2.0` (`MODULE_LICENSE("GPL")`).
