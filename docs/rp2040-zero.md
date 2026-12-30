# RP2040-Zero Setup Notes

RP2040-Zero boards are small, low-cost alternatives to the KB2040. They are sold
under many names, typically for around $1-3 each on AliExpress, and all work
similarly.

<!-- markdownlint-disable-next-line MD033 -->
<img src="images/rp2040-zero.jpg" width="700"
  alt="RP2040-Zero on a perfboard, wired as a UPDI programmer with a 5-wire cable">

*The RP2040-Zero version on a perfboard. The resistor is soldered directly
across pads 4 and 5.*

## Build Option

To skip the build, download `updi-programmer-rp2040-zero.uf2` from the
[latest release](https://github.com/rotteneggpie/updi-programmer/releases/latest).

On the RP2040-Zero, the NeoPixel is on pin 16 (instead of 17 on the KB2040). To
build for it, run this from the repo root:

```bash
mkdir -p build && cd build
cmake -DWS2812_PIN=16 ..
make -j4
```

## Wiring

The pin numbering on the RP2040-Zero matches the GPIO numbers used in the code:

* **Port 0 (Debug):** Solder to pads `0` (TX) and `1` (RX).
* **Port 1 (UPDI):** Solder to pads `4` (TX) and `5` (RX).
