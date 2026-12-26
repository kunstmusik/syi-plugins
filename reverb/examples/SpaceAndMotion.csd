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

; The short clicks expose the onset. A steady tone makes pitch movement
; easy to hear after the source cuts off. Both channels stay in phase.
instr 1
  aClick = rand:a(.3, .22) * linseg:a(0, .0005, 1, .013, 0, 1, 0)
  aBow = linseg:a(0, .52, 0, .10, 1, .42, .8, .04, 0, 1, 0)
  aTone = .085*poscil:a(1, 196) + .036*poscil:a(1, 588) + .014*poscil:a(1, 1372)
  aIn = aClick + aTone*aBow
  iDry = .55
  aDry = aIn*iDry
  if p4 == 0 then
    aDry = aIn
    aL = 0
    aR = 0
  elseif p4 == 1 then
    aL, aR = dplate(aIn, .83, .18, 1, .9, .85)
  elseif p4 == 2 then
    aL, aR = lushhall(aIn, aIn, 5, 1.25, .72, .42, p6, 1.15)
  elseif p4 == 3 then
    aL, aR = wanderhall(aIn, aIn, 5, .28, 1.2, 2.5, p6, 350, 1.15)
  else
    aL, aR = bloomverb(aIn, aIn, 5, p6, .9, .23, .6)
  endif
  out(aDry + p5*aL, aDry + p5*aR)
endin
</CsInstruments>
<CsScore>
;   cue  run  mode  wet trim   control
i1   0    2    0    0.000000   0     ; dry
i1   2    8    1    0.809586   0     ; long plate
i1  10    8    2    1.021762   0     ; static hall
i1  18    8    2    1.423730   2.4   ; chorus hall
i1  26    8    3    1.255801    .05  ; early emphasis
i1  34    8    3    0.995542    .95  ; late emphasis
i1  42    8    4    0.228892   0     ; immediate bloom
i1  50    8    4    0.350842   1.35  ; slow bloom
e
</CsScore>
</CsoundSynthesizer>
