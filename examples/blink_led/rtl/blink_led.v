/*
 * blink_led - Blinks the red channel of the Forgix on-board RGB LED (D1).
 *
 * Target : Efinix Trion T8F49 (Forgix board, Adiuvo Engineering).
 * Clock  : 32 MHz oscillator (Y2, ECS-2520MV) on ball B4 (GPIOL_20 / PLLIN).
 *          The oscillator is gated by the RP2350 (OSC_EN); the loader firmware
 *          enables it around configuration, so a valid clock is present once
 *          the design is running.
 * LEDs   : common-anode RGB LED, active-low. Drive 0 to light a channel.
 *          Red = E1 (GPIOL_10), Green = F1 (GPIOL_06), Blue = G1 (GPIOL_05),
 *          taken from the board schematic (net "R" -> E1, in series with the
 *          680 R resistor R7, the classic red-channel value).
 *
 * No reset: Trion flip-flops power up to 0 at the end of configuration, so the
 * free-running counter starts from a known state without an explicit reset.
 */

module blink_led #(
  parameter blink_bit = 24    /* MSB tap: ~0.95 Hz blink from a 32 MHz clock */
) (
  input  wire aclk,
  output wire led_r_n,
  output wire led_g_n,
  output wire led_b_n
);

  reg [blink_bit:0] count;

  always @(posedge aclk)
    begin
      count <= count + 1'b1;
    end

  /* Active-low outputs: 0 lights the channel, 1 keeps it off. */
  /* Blink red; hold green and blue off. */
  assign led_r_n = ~count[blink_bit];
  assign led_g_n = 1'b1;
  assign led_b_n = 1'b1;

endmodule
