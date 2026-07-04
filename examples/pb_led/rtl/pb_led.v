/*
 * pb_led - RGB LED blink demo driven by the user push-button (SW1).
 *
 * By default the LED blinks RED. While SW1 is held down it blinks BLUE
 * instead. Green is always off.
 *
 * Target : Efinix Trion T8F49 (Forgix board, Adiuvo Engineering).
 * Clock  : 32 MHz oscillator (Y2) on ball B4 (GPIOL_20 / PLLIN).
 * Button : SW1 on ball G5 (GPIOR_34), active-low (pressed = 0). An internal
 *          weak pull-up is enabled on the pin (see pb_led_io.isf).
 * LEDs   : common-anode RGB LED, active-low (0 = lit).
 *          Red = E1, Green = F1, Blue = G1 (from the board schematic).
 *
 * No reset: Trion flip-flops power up to 0 at the end of configuration.
 */

module pb_led #(
  parameter blink_bit = 24    /* MSB tap: ~0.95 Hz blink from a 32 MHz clock */
) (
  input  wire aclk,
  input  wire pb_n,
  output wire led_r_n,
  output wire led_g_n,
  output wire led_b_n
);

  reg [blink_bit:0] count;
  reg [1:0]         pb_sync;

  wire blink;
  wire pressed;

  always @(posedge aclk)
    begin
      count <= count + 1'b1;
      pb_sync <= {pb_sync[0], pb_n};
    end

  assign blink   = count[blink_bit];
  assign pressed = ~pb_sync[1];   /* synchronized active-low button: 1 = pressed */

  /* Active-low LEDs. Blink red when released, blue when pressed; green off. */
  assign led_r_n = ~(blink & ~pressed);
  assign led_g_n = 1'b1;
  assign led_b_n = ~(blink & pressed);

endmodule
