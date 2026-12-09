# OpenPocket v109 · build 1009

When you assign a stomp action by holding a footswitch and pressing a block button, that press stays out of the double-tap sequence. The next tap plays the newly assigned action.

## Play live

- **Edit footswitch gestures on the pedal.** From PLAY, tap **HOME → FX → FX**. Turn PARA to select Left Double, Left Hold, Right Double or Right Hold. Press PUSH to edit, turn to choose an action and press again to apply. HOME backs out. Hold PUSH to save the assignments with the patch. The web editor can edit the same settings.
- **Double tap for the next patch.** In Stomp and Scene modes, an unset double tap on either footswitch goes to the next patch. Existing action assignments take precedence. Choose **Off** to disable a gesture on a particular patch. Patch mode keeps its normal per-press navigation. A switch assigned to momentary Whammy in Stomp mode follows press and release.
- **Restore blocks after overload.** When PLAY shows **SHED**, press **FX + PUSH** together to retry the paused blocks. You can also press PUSH from Global → Diagnostics. The load safeguard runs again if the patch still exceeds the available processing time.

## Sounds

- **Sixpence** joins BOOST / PREAMP with independent Volume and Gain. The shipped rail limits restore loud-input dynamics while keeping the existing EQ and tapers. In the BlackBox recordings, strongest-input compression at 440 Hz was within 0.20 dB of the physical reference across all 16 active control combinations. At Volume 50 and Gain 50, 220 Hz THD fell from 22.27% to 1.30% compared with the initial model.
- **Lowest Octave HQ** uses the evaluated low-note tracking layout for the octave-down voice. RANGE continues to set the upper note cutoff for that voice.

The [v107 Leveller, global EQ and limiter](SOUNDS-AND-CONTROLS.md#global-settings) are available across presets. See the [pedal controls guide](SOUNDS-AND-CONTROLS.md) and [installation and recovery guide](BUILDING.md).

| Pedal | Firmware file |
|---|---|
| Donner Pocket X | `PocketX_1009.fwsc` |
| M-VAVE BlackBox | `BlackBox_1009.fwsc` |
