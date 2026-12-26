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

; Same two test sounds each time. The brief noise burst exposes discrete
; echoes. A sustained, harmonically rich tone makes movement easier to hear.
instr 1
  aNoise = rand:a(1, .37)
  aHit = linseg:a(0, .0003, 1, .012, 0, 1, 0)
  aGate = linseg:a(0, .8, 0, .02, 1, .45, .8, .04, 0, 1, 0)
  aTone = vco2(.18, 220)
  aSend = aNoise * aHit * .38 + aTone * aGate

  if p4 == 1 then
    aL, aR = reverbsc(aSend, aSend, .8, 12000)
  elseif p4 == 2 then
    aL, aR = scatterverb(aSend, aSend, 2.6, 1.3, .5)
  else
    aL, aR = scatterverb(aSend, aSend, 7, 3.5, 1, 1.6)
  endif
  ; Set iDry to zero to isolate the tails. p5 trims the wet level.
  iDry = .6
  out(iDry*aSend + p5*aL, iDry*aSend + p5*aR)
endin
</CsInstruments>
<CsScore>
; start  duration  mode  wet
i1 0      4         1     .65 ; reverbsc
i1 4      4         2     .43 ; scatterverb, similar overall decay
i1 8      9         3     .46 ; scatterverb, larger and longer
e
</CsScore>
</CsoundSynthesizer>
