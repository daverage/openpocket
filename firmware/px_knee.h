/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket — the output's soft knee: from 0.8 of full scale the same slope, then bending towards full scale (never
 * reached) instead of a hard clip, whose corners crackle on the loudest notes. Shared by dsp_out (px_audio.h) and USB
 * audio (px_uaudio.h); tests/test_dsp_out.c checks dsp_out bit for bit against the function before it.
 */
#pragma once

static inline float px_knee(float v)
{
    float m = v < 0.0f ? -v : v;
    if (m > 0.8f) {
        const float t = (m - 0.8f) * 5.0f;
        m = 0.8f + 0.2f * t / (1.0f + t);
        v = v < 0.0f ? -m : m;
    }
    return v;
}
