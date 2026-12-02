# OpenPocket v106

- **The processor runs at 396 MHz** (was 360 MHz). At boot, before the second core, audio and interrupts, PLL1 is moved from x270 to x297
  (24 MHz / 12 x 297 = 594 MHz, system clock 2/3 of it). The two cores, the DSP and the buses (HSB 198 MHz, LSB 66 MHz) follow. The crystal-based
  TIMER4, the audio clock (PLL0) and the USB clock do not change. If the registers do not read back as set, the stock clock is put back.
- Measured on a BlackBox (v106 test build, 2026-12-02): the DSP load drops by 9-10 % relative (Ziggy 64 -> 58 %, OCTAVE 52 -> 48 %); POLY OCTAVE 2
  with VALVE, compression and modulation holds 78 % for 10 minutes with no late block, clip, bypass or load shed; USB reamp runs for 30 s with no
  underrun and the same sample-rate offset as at 360 MHz (+487 ppm); a 440 Hz tone through bypass is unchanged (wet/dry ratio 1.0000000);
  preset commits read back identical and scene changes work; a firmware update written from 396 MHz completed.
- The clock was verified with TIMER4 (a 1M-iteration loop of 9.0 cycles: 600,001 ticks at 360 MHz, 545,455 at 396), not only from the PLL registers.
- The Bluetooth test image stays at 360 MHz: its controller library takes the system clock as 360 MHz.
- `OP_CPU_MULT=270` builds the stock clock. `node tools/op.mjs package-clock-probe` builds a test image that shows the clock registers and the timing at boot.
