// SPDX-License-Identifier: GPL-3.0-only
#pragma once
/* v110: the reamp levels (docs/USB-AUDIO.md, "Reamp mode"), steps of 1 dB from -24 to +12, PX_RA_ZERO = 0 dB (the v102 behaviour).
 * px_ra_in: the playback into the pedal's input. px_ra_out: the wet (left) channel of the recording; the dry one is the reference
 * and is not scaled. The store keeps both (px_store.h, the settings block); reamp itself (ua_reamp) is never stored. */
#define PX_RA_ZERO 24u
#define PX_RA_MAX  36u
static uint8_t px_ra_in = PX_RA_ZERO, px_ra_out = PX_RA_ZERO;
static const float px_ra_gain[PX_RA_MAX + 1u] = {0.0630957f, 0.0707946f, 0.0794328f, 0.0891251f, 0.1000000f, 0.1122018f, 0.1258925f, 0.1412538f, 0.1584893f, 0.1778279f, 0.1995262f, 0.2238721f, 0.2511886f, 0.2818383f, 0.3162278f, 0.3548134f, 0.3981072f, 0.4466836f, 0.5011872f, 0.5623413f, 0.6309573f, 0.7079458f, 0.7943282f, 0.8912509f, 1.0000000f, 1.1220185f, 1.2589254f, 1.4125375f, 1.5848932f, 1.7782794f, 1.9952623f, 2.2387211f, 2.5118864f, 2.8183829f, 3.1622777f, 3.5481339f, 3.9810717f};
