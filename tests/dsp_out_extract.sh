#!/bin/sh
# prints dsp_out() as it is in firmware/px_audio.h (the definition, not the forward declaration), for tests/test_dsp_out.c
awk '/^static void dsp_out\(void\)[ \t]+\/\*/ {p=1} p {print} p && /^}/ {exit}' "${1:-firmware/px_audio.h}"
