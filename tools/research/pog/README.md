# POG OCTAVE HQ benches (docs/research/POG-OCTAVE.md)

Host tools behind the research note. Run from the repository root.

```
cc -O2 -fno-builtin -ffp-contract=off -Iengine tools/research/pog/hqraw.c engine/px_dsp.c firmware/px_math.c -lm -o build/hqraw
# raw float32 mono 44.1 kHz in -> the PITCH block alone -> raw out:  hqraw in.raw out.raw TYPE p0 p1 p2 p3 [p4]
# TYPE 4 = POLY OCTAVE HQ, 8 = POG OCTAVE HQ (DRY, OCT -1, OCT +1, CHARACTER). Every POG tuning value can be set:
POG="h3=0.08,tr=0,hx=0" build/hqraw in.raw out.raw 8 0 0 100 100
```

| script | what it measures |
|---|---|
| `ana.py REC DIR micro,pog,ps2,op:TAG` | the thesis recordings against our renders (`DIR/<piece>_<TAG>.raw`): input-related ratio, off-harmonic energy, roughness proxy, octave bands, attack |
| `sine.py DIR "POG=..." CHAR` | the input's 1st, 3rd..6th multiples against the octave, sines 110..880 Hz |
| `bat.py DIR` | two-tone intermodulation, pitch, onset latency, aliasing, low-level decay |
| `dn.py DIR` | the -1's spectral balance and crest factor |

The reference recordings (dry, Micro POG, POG, ERB-PS2) are on the thesis companion page,
https://research.spa.aalto.fi/publications/theses/thuillier_mst/ ; they are not ours to redistribute and are not in this repository.
The scripts expect `hqraw` next to them (`S/hqraw`): copy the built binary into the working folder you pass as DIR.
