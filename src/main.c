#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/structs/uart.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include "tusb.h"
#include "ws2812.pio.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// Default NeoPixel pin if not specified by CMake
// Note 1: If your board does not have a NeoPixel, just define this to an
// empty/unused pin! The code MUST have a valid GPIO pin defined here to compile
// successfully.
// Note 2: This outputs a 800kHz data signal. It will NOT work with an ordinary
// LED.
#ifndef WS2812_PIN
#define WS2812_PIN 17
#endif

#ifndef DEFAULT_BAUD_RATE
#define DEFAULT_BAUD_RATE 115200
#endif
// UART 0 (D0/D1 on KB2040 corresponds to TX=0, RX=1) -> mapped to CDC 0
#define UART0_ID uart0
#define UART0_TX_PIN 0
#define UART0_RX_PIN 1

// UART 1 (D4/D5 on KB2040 corresponds to TX=4, RX=5) -> mapped to CDC 1
#define UART1_ID uart1
#define UART1_TX_PIN 4
#define UART1_RX_PIN 5

#define RING_BUF_SIZE 2048
typedef struct {
  uint8_t buffer[RING_BUF_SIZE];
  volatile uint32_t head;
  volatile uint32_t tail;
} ring_buffer_t;

static ring_buffer_t rx_buf0 = {0}, rx_buf1 = {0};

volatile uint32_t last_port0_activity_ms = 0;
volatile uint32_t last_port1_activity_ms = 0;

typedef enum {
  NEOPIXEL_STATE_OFF = 0,
  NEOPIXEL_STATE_ORANGE = 1,
  NEOPIXEL_STATE_PURPLE = 2
} neopixel_state_t;

static inline void put_pixel(uint32_t pixel_grb) {
  pio_sm_put_blocking(pio0, 0, pixel_grb << 8u);
}

static inline uint32_t urgb_u32(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint32_t)(r) << 8) | ((uint32_t)(g) << 16) | (uint32_t)(b);
}

static inline uint32_t color_u32(neopixel_state_t state) {
  switch (state) {
  case NEOPIXEL_STATE_ORANGE:
    return urgb_u32(40, 15, 0);
  case NEOPIXEL_STATE_PURPLE:
    return urgb_u32(20, 0, 40);
  case NEOPIXEL_STATE_OFF:
  default:
    return urgb_u32(0, 0, 0);
  }
}

static inline void set_pixel_to_state(neopixel_state_t desired_state,
                                      neopixel_state_t *state) {
  if (*state != desired_state) {
    put_pixel(color_u32(desired_state));
    *state = desired_state;
  }
}

static inline void ring_buf_push(ring_buffer_t *rb, uint8_t val) {
  uint32_t next = (rb->head + 1) % RING_BUF_SIZE;
  if (next != rb->tail) {
    rb->buffer[rb->head] = val;
    rb->head = next;
  }
}

static inline bool ring_buf_pop(ring_buffer_t *rb, uint8_t *val) {
  if (rb->head == rb->tail)
    return false;
  *val = rb->buffer[rb->tail];
  rb->tail = (rb->tail + 1) % RING_BUF_SIZE;
  return true;
}

// UART 0 Interrupt Handler
void on_uart0_rx() {
  uint32_t status = uart_get_hw(UART0_ID)->rsr;
  if (status &
      (UART_UARTRSR_BE_BITS | UART_UARTRSR_PE_BITS | UART_UARTRSR_FE_BITS)) {
    uart_get_hw(UART0_ID)->rsr = 0; // Clear errors
  }
  while (uart_is_readable(UART0_ID)) {
    ring_buf_push(&rx_buf0, uart_getc(UART0_ID));
  }
}

// UART 1 Interrupt Handler
void on_uart1_rx() {
  uint32_t status = uart_get_hw(UART1_ID)->rsr;
  if (status &
      (UART_UARTRSR_BE_BITS | UART_UARTRSR_PE_BITS | UART_UARTRSR_FE_BITS)) {
    uart_get_hw(UART1_ID)->rsr = 0; // Clear errors
  }
  while (uart_is_readable(UART1_ID)) {
    ring_buf_push(&rx_buf1, uart_getc(UART1_ID));
  }
}

void setup_uart(uart_inst_t *uart, uint tx_pin, uint rx_pin, uint32_t baud,
                irq_handler_t handler) {
  uart_init(uart, baud);
  gpio_set_function(tx_pin, GPIO_FUNC_UART);
  gpio_set_function(rx_pin, GPIO_FUNC_UART);
  gpio_pull_up(rx_pin);
  uart_set_hw_flow(uart, false, false);
  uart_set_format(uart, 8, 1, UART_PARITY_NONE);
  uart_set_fifo_enabled(uart, true);

  int UART_IRQ = (uart == uart0) ? UART0_IRQ : UART1_IRQ;
  irq_set_exclusive_handler(UART_IRQ, handler);
  irq_set_enabled(UART_IRQ, true);
  uart_set_irq_enables(uart, true, false);
}

// Forward CDC to UART
void cdc_to_uart(uint8_t itf, uart_inst_t *uart) {
  if (tud_cdc_n_available(itf)) {
    if (itf == 0) {
      last_port0_activity_ms = to_ms_since_boot(get_absolute_time());
    } else if (itf == 1) {
      last_port1_activity_ms = to_ms_since_boot(get_absolute_time());
    }
    uint8_t buf[256];
    uint32_t count = tud_cdc_n_read(itf, buf, sizeof(buf));
    for (uint32_t i = 0; i < count; i++) {
      while (!uart_is_writable(uart))
        tud_task();
      uart_putc_raw(uart, buf[i]);
    }
  }
}

// Forward UART (Ring Buffer) to CDC
void ring_buf_to_cdc(ring_buffer_t *rb, uint8_t itf) {
  uint8_t ch;
  bool activity = false;
  while (ring_buf_pop(rb, &ch)) {
    activity = true;
    // If we have data but no CDC room, wait slightly
    uint32_t retry = 1000;
    while (tud_cdc_n_write_available(itf) == 0 && retry--)
      tud_task();
    if (tud_cdc_n_write_available(itf)) {
      tud_cdc_n_write_char(itf, ch);
    }
  }
  if (activity) {
    if (itf == 0) {
      last_port0_activity_ms = to_ms_since_boot(get_absolute_time());
    } else if (itf == 1) {
      last_port1_activity_ms = to_ms_since_boot(get_absolute_time());
    }
  }
  tud_cdc_n_write_flush(itf);
}

void tud_cdc_line_coding_cb(uint8_t itf,
                            cdc_line_coding_t const *p_line_coding) {
  uart_inst_t *uart = (itf == 0) ? UART0_ID : UART1_ID;
  uart_set_baudrate(uart, p_line_coding->bit_rate);
  uint stop_bits = (p_line_coding->stop_bits == 0) ? 1 : 2;
  uart_parity_t parity = UART_PARITY_NONE;
  if (p_line_coding->parity == 1)
    parity = UART_PARITY_ODD;
  else if (p_line_coding->parity == 2)
    parity = UART_PARITY_EVEN;
  uart_set_format(uart, 8, stop_bits, parity);
}

void tud_cdc_send_break_cb(uint8_t itf, uint16_t duration_ms) {
  uint tx_pin = (itf == 0) ? UART0_TX_PIN : UART1_TX_PIN;
  if (duration_ms != 0) {
    gpio_init(tx_pin);
    gpio_set_dir(tx_pin, GPIO_OUT);
    gpio_put(tx_pin, 0);
    if (itf == 0) {
      last_port0_activity_ms = to_ms_since_boot(get_absolute_time());
    } else if (itf == 1) {
      last_port1_activity_ms = to_ms_since_boot(get_absolute_time());
    }
  } else {
    gpio_set_function(tx_pin, GPIO_FUNC_UART);
  }
}

int main(void) {
  set_sys_clock_khz(125000, true);

  // Initialize PIO NeoPixel driver on pio0, sm 0
  uint offset = pio_add_program(pio0, &ws2812_program);
  ws2812_program_init(pio0, 0, offset, WS2812_PIN, 800000, false);
  put_pixel(urgb_u32(0, 0, 0)); // Start off

  tusb_init();
  setup_uart(UART0_ID, UART0_TX_PIN, UART0_RX_PIN, DEFAULT_BAUD_RATE,
             on_uart0_rx);
  setup_uart(UART1_ID, UART1_TX_PIN, UART1_RX_PIN, DEFAULT_BAUD_RATE,
             on_uart1_rx);

  neopixel_state_t current_led_state = NEOPIXEL_STATE_OFF;

  while (1) {
    tud_task();
    cdc_to_uart(0, UART0_ID);
    cdc_to_uart(1, UART1_ID);
    ring_buf_to_cdc(&rx_buf0, 0);
    ring_buf_to_cdc(&rx_buf1, 1);

    // NeoPixel UI updates
    uint32_t current_ms = to_ms_since_boot(get_absolute_time());
    bool is_port0_transferring_data =
        (last_port0_activity_ms > 0 &&
         (current_ms - last_port0_activity_ms) < 250);
    bool is_port1_transferring_data =
        (last_port1_activity_ms > 0 &&
         (current_ms - last_port1_activity_ms) < 250);

    if (is_port0_transferring_data) {
      set_pixel_to_state(NEOPIXEL_STATE_PURPLE, &current_led_state);
    } else if (is_port1_transferring_data) {
      set_pixel_to_state(NEOPIXEL_STATE_ORANGE, &current_led_state);
    } else {
      set_pixel_to_state(NEOPIXEL_STATE_OFF, &current_led_state);
    }
  }
  return 0;
}
