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

; The return includes a 256-sample FFT delay plus the group delay
; of the classic DC blocker (254 samples).
instr 2
  ; Set iDry to zero to hear just the returns after the reference.
  iDry = .65
  aDry = iDry * gaSend
  if p4 == 0 then
    aDry = gaSend
    aL = 0
    aR = 0
  else
    aL, aR = dvnverb(gaSend, p4, p5, p6, 101)
  endif
  iWet = p7  ; matched wet energy for this particular excitation
  out(aDry + iWet*aL, aDry + iWet*aR)
  clear(gaSend)
endin
</CsInstruments>
<CsScore>
;   cue  run  tail (s)  initial pulses/s  brightness  wet trim
i2  0    2    0         0                 0     0.000   ; dry
i2  2    3    .9        1600              .5    0.394   ; short
i2  5    4    2.2       1600              .5    0.256   ; longer
i2  9    4    2.2       2300              .5    0.314   ; denser
i2 13    4    2.2       2300              0     0.321   ; dark
i2 17    4    2.2       2300              1     0.312   ; bright

i1   .1  1.5
i1  2.1  1.5
i1  5.1  1.5
i1  9.1  1.5
i1 13.1  1.5
i1 17.1  1.5
e
</CsScore>
</CsoundSynthesizer>
