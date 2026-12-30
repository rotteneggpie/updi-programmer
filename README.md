# UPDI Programmer

A single-cable UPDI programmer and serial monitor for modern AVR
microcontrollers (ATtiny 1-series and 2-series, AVR-DA, DB and DD), built from
an RP2040 board and one 4.7 kΩ resistor.

The board shows up as two USB serial ports: one for the serial monitor, one for
programming with SerialUPDI. Both work at the same time over a single USB
connection.

This project is highly inspired by Spence Konde's
[SerialUPDI guide](https://github.com/SpenceKonde/AVR-Guidance/blob/master/UPDI/jtag2updi.md),
which shows how to turn a plain USB serial adapter and a resistor into a UPDI
programmer. Here an RP2040 board takes the place of the adapter. Its second
serial port makes debugging easy: you can program the chip and watch its serial
output without swapping cables or adapters.

Why an RP2040? Its built-in USB can present several serial ports over one cable,
and it has two hardware UARTs to connect them to. The second port comes for
free, where a typical USB serial adapter gives you only one.

This project is only the hardware bridge. The programming itself is done by
[megaTinyCore](https://github.com/SpenceKonde/megaTinyCore) (ATtiny) and
[DxCore](https://github.com/SpenceKonde/DxCore) (AVR-DA/DB/DD) by Spence Konde.
These Arduino cores bring the compiler, the chip support and the SerialUPDI
upload tool; without them, `arduino-cli` could not program these chips. See
[Credits](#credits).

Any RP2040 board works. The [Adafruit KB2040](https://www.adafruit.com/product/5302)
is used here because it is compact and has clear pin labels. For the smaller
RP2040-Zero boards, see [docs/rp2040-zero.md](docs/rp2040-zero.md). These boards
have a USB-C port, which is nice.

<!-- markdownlint-disable-next-line MD033 -->
<img src="docs/images/kb2040.jpg" width="700"
  alt="KB2040 on a perfboard, wired as a UPDI programmer with a 5-wire cable">

*The KB2040 version on a perfboard. The resistor is soldered directly across
pins 4 and 5.*

| Feature | Specification |
| :--- | :--- |
| **Microcontroller** | Raspberry Pi RP2040 (e.g. KB2040, RP2040-Zero, etc) |
| **Programming Speed** | 230,400 baud by default, 345,600 recommended maximum (tested up to 400,000 on an AVR128DA28) |
| **Serial Bridge Speed** | Tested up to 1,000,000 baud (loopback) |
| **Parity** | Dynamic (Supported 8N1, 8E1, 8E2, etc.) |
| **USB Break Signal** | Passed on to the TX pins (SerialUPDI does not need it) |
| **Ports** | Dual Virtual COM (Port 0: D0/D1, Port 1: D4/D5) |
| **Status LED** | Onboard NeoPixel (Port 0 = Purple 🟣, Port 1 = Orange 🟠) |

## Wiring

### Pin mapping

The firmware provides two independent USB-to-Serial bridges:

| USB Port | Function | TX Pin (Output) | RX Pin (Input) | Indicator Color |
| :--- | :--- | :--- | :--- | :--- |
| **Port 0** | Debug / Serial | **D0 (TX)** | **D1 (RX)** | **Purple** 🟣 |
| **Port 1** | UPDI Programmer | **D4** | **D5** | **Orange** 🟠 |

### UPDI

1. Connect a **4.7kΩ resistor** between **D4 (TX)** and **D5 (RX)** on the
   programmer.
2. Connect **D5 (RX)** directly to the **UPDI** pin of the target AVR.
3. Connect **GND** to the target GND, and **3.3V** to the target VCC.

To use another resistor value, see
[Choosing the resistor](docs/how-it-works.md#choosing-the-resistor).

### Serial monitor

- Connect the AVR's TX pin (e.g. PA0 on the AVR-DA) to **D1 (RX)** on the
  KB2040, and share the ground.
- Use the same baud rate in the AVR code and the serial monitor. The port
  follows the rate the serial monitor sets, and starts at 115200 baud.

## Build and flash

### Ready-made firmware

You can skip the build and download the firmware from the
[latest release](https://github.com/rotteneggpie/updi-programmer/releases/latest),
then follow [Flash the board](#flash-the-board):

- **KB2040:** `updi-programmer-kb2040.uf2`
- **RP2040-Zero:** `updi-programmer-rp2040-zero.uf2`

The KB2040 file should also work on a Raspberry Pi Pico, but without the status
LED. Leave GP17 unconnected there, because the firmware drives that pin. It does
not run on the Pico 2, which has a different chip.

### Prerequisites

Before building, ensure you have the following installed on your system:

- **[ARM GCC Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads)**
  (`arm-none-eabi-gcc`). *Alternative: The [xPack GNU Arm Embedded GCC](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases)
  repository provides excellent, easy-to-extract pre-compiled binaries for
  MacOS, Linux, and Windows.*
- **CMake** (`cmake`)
- **Make** (`make`)
- **Python 3** (used by the Pico SDK during the build)
- **A C++ compiler for your own computer** (such as `g++` or `clang++`). The
  Pico SDK uses it to build `picotool`, which generates the UF2 file.
- **[Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk)** (For a
  full install guide, see the [Getting Started PDF](https://datasheets.raspberrypi.com/pico/getting-started-with-pico.pdf)).
  *Note: While the official documentation heavily promotes their VS Code
  extension, this project is designed to be built entirely from the command
  line. You only need to clone the SDK repository and do not need to install
  the VS Code plugin.*

**How to Install the Pico SDK via Terminal:**
Because the official documentation can be overly convoluted with IDE setups,
here is the simplest way to get the core SDK on Mac, Linux, or WSL:

```bash
# 1. Clone the repository to a folder of your choice (e.g., ~/pico)
mkdir -p ~/pico
cd ~/pico
git clone https://github.com/raspberrypi/pico-sdk.git

# 2. Enter the folder and initialize the required submodules (TinyUSB, etc.)
cd pico-sdk
git submodule update --init

# 3. Add the SDK to your environment variables (see below)
```

**Environment Setup**
You will need to ensure the Pico SDK and your toolchain are properly exported in
your environment variables (usually in your `~/.bashrc` or `~/.zshrc`). Example:

```bash
# Point to your local pico-sdk installation
export PICO_SDK_PATH=$HOME/pico/pico-sdk

# If your arm-none-eabi-gcc is not securely in your system PATH, define it here:
export PICO_TOOLCHAIN_PATH=$HOME/xpack-arm-none-eabi-gcc-14.2.1-1.1/bin
```

### Build

Clone this repo, then build from its root:

```bash
git clone https://github.com/rotteneggpie/updi-programmer.git
cd updi-programmer
mkdir -p build && cd build
cmake ..
make -j4
```

The first build takes longer, because the Pico SDK downloads and builds
`picotool`.

If CMake stops with `Incompatible picotool installation found`, your system has
an older `picotool` than the SDK needs (Debian 13 does, for example). Tell the
SDK to build its own copy:

```bash
cmake -DPICOTOOL_FORCE_FETCH_FROM_GIT=1 ..
make -j4
```

*Note: You can override the default NeoPixel pin (e.g., the RP2040 Zero uses
pin 16) and the default baud rate during the CMake step:*

```bash
cmake -DWS2812_PIN=16 -DDEFAULT_BAUD_RATE=230400 ..
make -j4
```

This generates `updi-programmer.uf2`.

### Flash the board

1. Connect the board to your computer while holding the **BOOT** button.
2. The board should appear as a drive named **RPI-RP2**.
3. Copy the `uf2` file to the drive:

    ```bash
    cp updi-programmer.uf2 /Volumes/RPI-RP2/
    ```

4. The board will automatically reboot and enumerate as two serial ports.

## Use

### Install the Arduino cores

Install [arduino-cli](https://arduino.github.io/arduino-cli/latest/installation/),
then the core for your chip:

| Chip | Core |
| :--- | :--- |
| ATtiny 0/1/2-series | `megaTinyCore:megaavr` |
| AVR-DA, DB, DD | `DxCore:megaavr` |

```bash
arduino-cli config add board_manager.additional_urls \
  https://drazzy.com/package_drazzy.com_index.json
arduino-cli core update-index
arduino-cli core install megaTinyCore:megaavr
arduino-cli core install DxCore:megaavr
```

### Find the ports

Check your serial ports. Port 0 is for your Serial Monitor, Port 1 is for
uploading:

```bash
ls /dev/cu.usbmodem*
# Example output: ...123456781 (Port 0), ...123456783 (Port 1)
# Port 1 (...3) is the one wired to D4/D5.
```

### Program with Arduino CLI

Compile the sketch, then upload it through port 1.

ATtiny3224, with megaTinyCore:

```bash
arduino-cli compile -b megaTinyCore:megaavr:atxy4:chip=3224 your_sketch
arduino-cli upload -b megaTinyCore:megaavr:atxy4:chip=3224 \
  -p /dev/cu.usbmodem123456783 -P serialupdi230k_wd1 your_sketch
```

For ATtiny chips, use `serialupdi230k_wd1`, not plain `serialupdi`. It waits 1 ms
after each page, so the chip can finish writing before the next one arrives.
Without the wait, uploads failed on all four chips we tried (ATtiny412, 417, 1624
and 3226). If you still have trouble, try the slower `serialupdi57k`.

AVR128DA28, with DxCore:

```bash
arduino-cli compile -b DxCore:megaavr:avrda:chip=avr128da28 your_sketch
arduino-cli upload -b DxCore:megaavr:avrda:chip=avr128da28 \
  -p /dev/cu.usbmodem123456783 -P serialupdi your_sketch
```

For faster uploads with DxCore, use `-P serialupdi345k` (345,600 baud) instead of
`-P serialupdi`. In our tests, 460,800 baud and above failed.

Both `serialupdi` and `serialupdi230k_wd1` program at 230,400 baud.

### Program without Arduino CLI

To upload, `arduino-cli` runs `prog.py`, the SerialUPDI tool that comes with
megaTinyCore and DxCore. You can run it yourself to flash a `.hex` file. For
example, for an AVR128DA28:

```bash
# The DxCore tools folder (macOS path; use your installed version)
cd ~/Library/Arduino15/packages/DxCore/hardware/megaavr/1.6.2/tools/

python3 prog.py \
  -u /dev/cu.usbmodem123456783 \
  -b 230400 \
  -d avr128da28 \
  -t uart \
  --fuses 6:0x04 7:0x00 8:0x00 \
  -f /path/to/your_compiled_file.hex \
  -a write \
  -v
```

The fuse values depend on the chip and the core version. To see the exact
command for your chip, add `-v` to `arduino-cli upload`.

For ATtiny chips, use the `prog.py` that comes with megaTinyCore and add `-wd 1`
for the 1 ms wait described above.

## Docs

- [RP2040-Zero](docs/rp2040-zero.md): build option and wiring for that board
- [How it works](docs/how-it-works.md): the single-wire connection, what the
  firmware does, and why it uses the Pico SDK

## Datasheets

- [ATtiny212/214/412/414/416](https://ww1.microchip.com/downloads/en/DeviceDoc/ATtiny212-214-412-414-416-DataSheet-DS40002287A.pdf)
- [ATtiny3224/3226/3227](https://ww1.microchip.com/downloads/en/DeviceDoc/ATtiny3224-3226-3227-Data-Sheet-DS40002345A.pdf)
- [AVR DA](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DA28-32-48-64-DataSheet-DS40002183B.pdf)
- [AVR DB](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DB28-32-48-64-DataSheet-DS40002247A.pdf)

## Credits

- [SerialUPDI guide](https://github.com/SpenceKonde/AVR-Guidance/blob/master/UPDI/jtag2updi.md)
  by Spence Konde: the inspiration for this project, and the source of the
  single-resistor wiring. SerialUPDI was written by Spence Konde and Quentin
  Bolsee.
- [megaTinyCore](https://github.com/SpenceKonde/megaTinyCore) and
  [DxCore](https://github.com/SpenceKonde/DxCore) by Spence Konde and
  contributors (LGPL-2.1): the Arduino cores, toolchain setup and SerialUPDI
  upload tool that this programmer is built to work with.
- [pymcuprog](https://github.com/microchip-pic-avr-tools/pymcuprog) by Microchip
  (MIT): the library SerialUPDI is based on.
- [Pico SDK](https://github.com/raspberrypi/pico-sdk) by Raspberry Pi and
  [TinyUSB](https://github.com/hathach/tinyusb) by Ha Thach: the base of the
  firmware.

None of the Arduino cores' code is included in this repo.

## License

MIT, see [LICENSE](LICENSE), except for these files, which keep their own
copyright notices:

- `pico_sdk_import.cmake` and `src/ws2812.pio`: from the Raspberry Pi Pico SDK
  and pico-examples, BSD-3-Clause.
- `src/usb_descriptors.c`: based on a TinyUSB example, MIT.
