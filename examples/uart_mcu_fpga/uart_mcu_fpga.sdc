# 32 MHz oscillator (Y2) on B4 / GPIOL_20 -> aclk
create_clock -period 31.25 -name aclk [get_ports {aclk}]
