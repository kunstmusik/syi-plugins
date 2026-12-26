<CsoundSynthesizer>
<CsOptions>
-d
</CsOptions>
<CsInstruments>
; SPDX-License-Identifier: Apache-2.0
sr = 48000
ksmps = 32
nchnls = 2
0dbfs = 1

gaSend = init:a(0)

; A noise snap followed by a muted sawtooth. Repeat the same excitation
; for each setting, leaving enough silence for the entire return to ring out.
instr 1
  aSnap = rand:a(.34, .37) * linseg:a(0, .0004, 1, .015, 0, 1, 0)
  aGate = linseg:a(0, 1.1, 0, .008, 1, .18, .55, .055, 0, 1, 0)
  gaSend += aSnap + vco2(.12, 196) * aGate
endin

; Start the mixer before the first hit. The direct sound leads the wet
; path by 256 samples (5.33 ms), acting as a short predelay.
instr 2
  ; Set iDry to zero to hear just the returns after the reference.
  iDry = .65
  aDry = iDry * gaSend
  if p4 == 0 then
    aDry = gaSend
    aL = 0
    aR = 0
  else
    aL, aR = edvnverb(gaSend, p4, p5, p6, 2200, 101)
  endif
  iWet = p7  ; matched wet energy for this particular excitation
  out(aDry + iWet*aL, aDry + iWet*aR)
  clear(gaSend)
endin
</CsInstruments>
<CsScore>
; Each pair of GEN07 tables spans the full response, in dB and brightness.
; Negative GEN numbers preserve absolute values. Segment lengths are in ms.
; Coupled rooms
f 1 0 -3300 -7    0 300 -18 3000 -60
f 2 0 -3300 -7  .95 300 .35 3000 .12
; Bloom
f 3 0 -3400 -7  -40 400 0 3000 -60
f 4 0 -3400 -7   .9 3400 .08
; Reverse
f 5 0 -760 -7   -60 750 0 10 -90
f 6 0 -760 -7    .1 750 1 10 1
; Gated
f 7 0 -310 -7     0 300 0 10 -90
f 8 0 -310 -7    .9 310 .9
; Brightening
f 9 0 -3000 -7    0 3000 -60
f 10 0 -3000 -7   0 850 1 2150 1
; Double bloom
f 11 0 -3200 -7 -40 150 0 350 -32 350 0 2350 -60
f 12 0 -3200 -7  .1 500 .1 350 1 2350 .3

;   cue  run   tail (s)  gain  brightness  wet trim
i2   0   2      0         0     0   0.000   ; dry
i2   2   5      3.3       1     2   0.891   ; coupled rooms
i2   7   5      3.4       3     4   0.914   ; bloom
i2  12   2.5    .76       5     6   1.222   ; reverse
i2  14.5 2      .31       7     8   1.420   ; gated
i2  16.5 5      3         9    10   0.415   ; brightening
i2  21.5 5      3.2      11    12   0.755   ; double bloom

i1   .1  1.5
i1  2.1  1.5
i1  7.1  1.5
i1 12.1  1.5
i1 14.6  1.5
i1 16.6  1.5
i1 21.6  1.5
e
</CsScore>
</CsoundSynthesizer>
