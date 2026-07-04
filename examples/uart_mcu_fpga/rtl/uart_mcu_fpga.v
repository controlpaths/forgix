/*
 * uart_mcu_fpga - set the RGB LED colour from single-character UART commands.
 *
 * The RP2350 bridges the USB CDC port to the FPGA's UART0 at 115200 baud
 * (GPIO2 = RP TX -> Trion F3, the FPGA's rx input). Each received byte
 * selects the RGB LED colour:
 *   'R' -> red      'G' -> green      'B' -> blue      'N' -> off
 * Any other byte is ignored and the current colour is held.
 *
 * Target : Efinix Trion T8F49 (Forgix board, Adiuvo Engineering).
 * Clock  : 32 MHz oscillator (Y2) on ball B4 (GPIOL_20 / PLLIN).
 * UART   : rx on ball F3 (GPIOL_02_CCK), from RP2350 UART0 TX, 115200-8-N-1.
 * LEDs   : common-anode RGB LED, active-low (0 = lit).
 *          Red = E1, Green = F1, Blue = G1 (from the board schematic).
 *
 * No reset pin: Trion flip-flops power up to 0 at the end of configuration,
 * so the LED starts off. The uart_rx synchroniser is held out of reset
 * (aresetn = 1) and settles to the idle-high line within two clocks.
 */

module uart_mcu_fpga #(
  parameter clks_per_bit = 278   /* 32 MHz / 115200 baud ~= 277.8 */
) (
  input  wire aclk,
  input  wire uart_rx,
  output wire led_r_n,
  output wire led_g_n,
  output wire led_b_n
);

  /* UART command bytes (ASCII) */
  localparam [7:0] CMD_RED   = 8'h52;   /* 'R' */
  localparam [7:0] CMD_GREEN = 8'h47;   /* 'G' */
  localparam [7:0] CMD_BLUE  = 8'h42;   /* 'B' */
  localparam [7:0] CMD_OFF   = 8'h4E;   /* 'N' */

  /* RGB register, active-high, one bit per channel: {red, green, blue} */
  localparam [2:0] COLOR_OFF   = 3'b000;
  localparam [2:0] COLOR_RED   = 3'b100;
  localparam [2:0] COLOR_GREEN = 3'b010;
  localparam [2:0] COLOR_BLUE  = 3'b001;

  reg [2:0] rgb;

  wire [7:0] rx_data;
  wire       rx_valid;

  uart_rx #(
    .clks_per_bit (clks_per_bit)
  ) u_uart_rx (
    .aclk           (aclk),
    .aresetn        (1'b1),          /* Trion has no reset; synchroniser self-settles */
    .data_out       (rx_data),
    .data_out_valid (rx_valid),
    .data_out_ready (1'b1),          /* always ready: consume every received byte */
    .rx             (uart_rx)
  );

  /* Latch the colour selected by each received command byte. */
  always @(posedge aclk)
    begin
      if (rx_valid)
        begin
          case (rx_data)
            CMD_RED:
              rgb <= COLOR_RED;
            CMD_GREEN:
              rgb <= COLOR_GREEN;
            CMD_BLUE:
              rgb <= COLOR_BLUE;
            CMD_OFF:
              rgb <= COLOR_OFF;
            default:
              rgb <= rgb;
          endcase
        end
    end

  /* Active-low RGB outputs (0 = channel lit). */
  assign led_r_n = ~rgb[2];
  assign led_g_n = ~rgb[1];
  assign led_b_n = ~rgb[0];

endmodule
