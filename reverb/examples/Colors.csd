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

; Identical seeded brush burst and inharmonic strike in every cue.
instr 1
  aBrush = rand:a(.32, .37) * linseg:a(0, .0005, 1, .036, 0, 1, 0)
  aRing = poscil:a(.11, 437) + poscil:a(.08, 1179) + poscil:a(.05, 3563)
  aEdge = poscil:a(.07, 7253) + poscil:a(.06, 10657) + poscil:a(.05, 14239)
  aHit = linseg:a(0, .58, 0, .001, 1, .055, .4, .19, 0, 1, 0)
  aSend = aBrush + (aRing + aEdge)*aHit

  ; Set iDry to zero to isolate the wet returns.
  iDry = .55
  aDry = iDry*aSend
  aL, aR = dplate(aSend, .68, .3, .98, .75, .32, p4)
  out(aDry + p5*aL, aDry + p5*aR)
endin
</CsInstruments>
<CsScore>
;   cue  run  mode  wet trim
i1   0   5    0     1.109514  ; modern
i1   5   5    1     1.197968  ; 1980s
i1  10   5    2     1.265547  ; 1970s
i1  15   5    3     1.396711  ; dark
i1  20   5    4     1.284637  ; warm
e
</CsScore>
</CsoundSynthesizer>
