# How it works

The RP2040 is a bridge: it passes bytes between USB and two UARTs. It does not
know the UPDI protocol. That part runs on the computer, in SerialUPDI: the
upload tool that comes with
[megaTinyCore](https://github.com/SpenceKonde/megaTinyCore) and
[DxCore](https://github.com/SpenceKonde/DxCore) by Spence Konde.

When you upload a sketch, `arduino-cli` takes everything it needs from the core:
the compiler, the chip definitions and the upload command. That command starts
SerialUPDI (`prog.py`, based on Microchip's `pymcuprog`), which speaks UPDI
through this board's port 1.

```text
 COMPUTER                      RP2040 BOARD                 TARGET AVR

 serial monitor <-- USB --> port 0 <-> UART0  D1 (RX) <---- TX

                                              D4 (TX) --[4.7k]--.
 SerialUPDI     <-- USB --> port 1 <-> UART1                    |
                                              D5 (RX) ----------+-- UPDI
```

## UPDI is a UART

UPDI (Unified Program and Debug Interface) is based on UART. Its bytes are
ordinary serial frames: a start bit, 8 data bits, an even parity bit and 2 stop
bits (8E2). That is why a programmer can be built from the TX and RX pins of a
normal UART, with no special programming hardware.

There are two differences from an ordinary serial port:

- It uses one wire instead of two, so only one side can talk at a time
  (half-duplex). The resistor described below takes care of this.
- The AVR has no fixed baud rate. Each command starts with a sync byte (`0x55`),
  and the AVR measures its timing to match the programmer's speed.

## One wire, two directions

UPDI uses a single wire for both directions, but a UART has separate TX and RX
pins. The resistor joins them, as described in Spence Konde's
[SerialUPDI guide](https://github.com/SpenceKonde/AVR-Guidance/blob/master/UPDI/jtag2updi.md):

- **Computer to AVR:** D4 drives the UPDI wire through the resistor.
- **AVR to computer:** the AVR drives the wire itself. The resistor makes D4
  weak enough for the AVR to pull the line low while D4 holds it high.

D5 always listens to the wire, so everything the programmer sends also comes
back as an echo. SerialUPDI expects the echo and discards it.

### Choosing the resistor

4.7 kΩ works for the ATtiny 1-series, ATtiny 2-series and AVR-DA/DB. The usable
range at 230,400 baud is about 2 kΩ to 4.7 kΩ:

- **Too low:** the AVR cannot pull the line down to a valid low level (below
  0.99 V). The ATtiny 1-series has the weakest output; 1 kΩ failed with it.
- **Too high:** the resistor and the capacitance of the wire (about 50 pF) slow
  the signal down. Above 5 kΩ it does not rise to 3.3 V fast enough.

No diode is needed.

## What the firmware does

### Follows the port settings

When a program on the computer opens a port, it sets the baud rate, parity and
stop bits. The firmware applies them to the matching UART straight away
(`tud_cdc_line_coding_cb`). UPDI needs this because it uses 8E2, while a serial
monitor normally uses 8N1.

### Passes on the break signal

A UPDI break holds the line low for longer than a normal byte, to reset the
AVR's UPDI interface. There are two ways to send one:

- **A slow zero byte:** SerialUPDI switches the port to 300 baud and sends `0x00`,
  which holds the line low for about 30 ms. To the firmware this is an ordinary
  byte, so it needs no special handling.
- **A USB break:** a program can also ask the port for a break directly. The
  firmware then takes the TX pin away from the UART, pulls it low, and gives it
  back when the break ends (`tud_cdc_send_break_cb`). SerialUPDI does not use
  this, but other programs may.

### Buffers incoming data

Bytes from the AVR can arrive while the RP2040 is busy with USB. A UART
interrupt stores them in a 2 KB ring buffer, one per port, and the main loop
sends them on to the computer.

### Shows activity on the LED

The NeoPixel lights up while data is moving, and for 250 ms after: purple for
port 0, orange for port 1. If both are active, purple wins.

The LED needs an exact 800 kHz signal, which the RP2040's PIO block generates
without using the CPU (`src/ws2812.pio`). Each bit takes 10 PIO cycles of
0.125 µs, and the time the pin stays high tells a 0 from a 1:

| Bit | High | Low |
| --- | --- | --- |
| 0 | 2 cycles (`T1`) | 8 cycles (`T2` + `T3`) |
| 1 | 7 cycles (`T1` + `T2`) | 3 cycles (`T3`) |

Every PIO instruction takes 1 cycle, and `[n]` adds `n` cycles of waiting. So
`[T1 - 1]` makes an instruction take exactly `T1` cycles.

## Why the Pico SDK and not Arduino

The first version used the Arduino core for the RP2040 (by Earle Philhower).
Both USB ports appeared, but SerialUPDI programming failed consistently:

- **Timing:** the Arduino layer added unpredictable delays between USB and the
  UART.
- **Missing features:** the standard Serial library had no support for the 8E2
  format that UPDI needs, or for the USB break signal.

The firmware was then rewritten in C with the Pico SDK, which gives direct
access to the UARTs and to the USB callbacks described above.

The initial version worked but still lost bytes occasionally at 230,400 baud
during chip erase and verify, because it polled the UARTs. Moving to interrupts
and ring buffers fixed it.
