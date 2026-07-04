/**
  Module name: uart_rx
  Author: PTrujillo
  Date: Jul26
  Description: UART receiver, 8 data bits, no parity, 1 stop bit. Delivers one byte at a time through a data/valid/ready handshake. Baud rate is set by the clks_per_bit parameter: aclk_freq / baud_rate. rx is double-flopped and start bits are re-checked at bit centre to reject glitches.
  Version: 1.0
  History:
    1.0 - Module created
**/

module uart_rx #(
  parameter clks_per_bit = 868 /* aclk cycles per UART bit period: aclk_freq / baud_rate */
)(
  input aclk,
  input aresetn,

  /* output data channel */
  output reg [7:0] data_out, /* byte received */
  output reg data_out_valid, /* output data valid, held until data_out_ready */
  input data_out_ready, /* downstream ready to accept */

  /* UART interface */
  input rx /* serial line, idles high */
);

  /* FSM states */
  localparam [1:0] ST_IDLE = 2'd0;
  localparam [1:0] ST_START = 2'd1;
  localparam [1:0] ST_DATA = 2'd2;
  localparam [1:0] ST_STOP = 2'd3;

  localparam [31:0] CNT_MAX = clks_per_bit - 1; /* aclk cycles per bit period, minus 1 */
  localparam [31:0] HALF_MAX = (clks_per_bit/2) - 1; /* half bit period, minus 1: aligns sampling to bit centres */
  localparam [2:0] LAST_BIT = 3'd7; /* index of the last data bit */

  reg [1:0] state;
  reg [31:0] clk_cnt; /* bit period counter */
  reg [2:0] bit_cnt; /* data bits received in the current byte */
  reg [7:0] rx_shift; /* receive shift register, LSB first */
  reg rx_sync_0; /* two-FF synchroniser for rx */
  reg rx_sync_1;
  reg rx_prev; /* previous cycle, for edge detection */

  wire rx_falling;

  always @(posedge aclk)
    if (!aresetn) begin
      state <= ST_IDLE;
      clk_cnt <= 32'd0;
      bit_cnt <= 3'd0;
      rx_shift <= 8'd0;
      rx_sync_0 <= 1'b1;
      rx_sync_1 <= 1'b1;
      rx_prev <= 1'b1;
      data_out <= 8'd0;
      data_out_valid <= 1'b0;
    end
    else begin
      rx_sync_0 <= rx;
      rx_sync_1 <= rx_sync_0;
      rx_prev <= rx_sync_1;

      if (data_out_valid && data_out_ready) begin
        data_out_valid <= 1'b0;
      end

      case (state)
        ST_IDLE: begin
          clk_cnt <= 32'd0;
          if (rx_falling) begin
            state <= ST_START;
          end
        end

        ST_START: begin
          if (clk_cnt == HALF_MAX) begin
            clk_cnt <= 32'd0;
            bit_cnt <= 3'd0;
            if (!rx_sync_1) begin
              state <= ST_DATA;
            end
            else begin
              state <= ST_IDLE; /* glitch: not a real start bit */
            end
          end
          else begin
            clk_cnt <= clk_cnt + 32'd1;
          end
        end

        ST_DATA: begin
          if (clk_cnt == CNT_MAX) begin
            clk_cnt <= 32'd0;
            rx_shift <= {rx_sync_1, rx_shift[7:1]};
            if (bit_cnt == LAST_BIT) begin
              state <= ST_STOP;
            end
            else begin
              bit_cnt <= bit_cnt + 3'd1;
            end
          end
          else begin
            clk_cnt <= clk_cnt + 32'd1;
          end
        end

        ST_STOP: begin
          if (clk_cnt == CNT_MAX) begin
            data_out <= rx_shift;
            data_out_valid <= 1'b1;
            state <= ST_IDLE;
          end
          else begin
            clk_cnt <= clk_cnt + 32'd1;
          end
        end

        default: state <= ST_IDLE;
      endcase
    end

  assign rx_falling = rx_prev && !rx_sync_1;

endmodule
