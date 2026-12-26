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
  if p4 == 0 then
    aDry = aSend
    aL = 0
    aR = 0
  elseif p4 == 1 then
    aL, aR = reverbsc(aSend, aSend, .8, 12000)
  elseif p4 == 2 then
    aL, aR = scatterverb(aSend, aSend, 3, 1.7, .45)
  elseif p4 == 3 then
    aL, aR = dplate(aSend, .68, .3, .98, .75, .32)
  elseif p4 == 4 then
    aL, aR = lushhall(aSend, aSend, 3, 1.1, .62, .34, .6, 1)
  elseif p4 == 5 then
    aL, aR = wanderhall(aSend, aSend, 3, .4, .38, .72, .42, 145, 1)
  else
    aL, aR = bloomverb(aSend, aSend, 3, .39, .78, .17, .45, 0)
  endif
  out(aDry + p5*aL, aDry + p5*aR)
endin
</CsInstruments>
<CsScore>
;   cue  run  mode  wet trim
i1   0   2    0     0.000000  ; dry
i1   2   5    1     0.720000  ; reverbsc
i1   7   5    2     0.600227  ; scatterverb
i1  12   5    3     1.109514  ; dplate
i1  17   5    4     1.256048  ; lushhall
i1  22   5    5     1.340497  ; wanderhall
i1  27   5    6     0.691793  ; bloomverb
e
</CsScore>
</CsoundSynthesizer>
