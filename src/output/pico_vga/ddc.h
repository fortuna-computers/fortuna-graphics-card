// DDC on the Pico 2 (inside the VGA output): reads the monitor's EDID once,
// at output_start; output_edid hands it out afterwards.
#pragma once

// Reads EDID block 0 over I2C1 (GP14 SDA, GP15 SCL), logging what came back.
// Blocks for ~15 ms, up to ~0.1 s when the monitor doesn't answer.
void ddc_read_edid(void);
