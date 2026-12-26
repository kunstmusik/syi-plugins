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

; A short brush stroke followed by a resonant metallic strike.
instr 1
  aBrush = rand:a(.28, .37) * linseg:a(0, .001, 1, .045, 0, 1, 0)
  aRing = poscil:a(.14, 311) + poscil:a(.09, 824) + poscil:a(.06, 1673)
  aStrike = linseg:a(0, .6, 0, .002, 1, .065, .45, .29, 0, 1, 0)
  aSend = aBrush + aRing*aStrike

  ; Set iDry to zero to isolate the returns after the reference.
  iDry = .55
  iWet = p5
  aDry = iDry*aSend
  if iWet == 0 then
    aDry = aSend
    aL = 0
    aR = 0
  elseif p6 == -1 then
    aL, aR = edvnverb(aSend, 3, 1, 2, 2200, 101)
  else
    aL, aR = bdvnverb(aSend, 3, 1, 2, 2200, 101, p4, p6)
  endif
  out(aDry + iWet*aL, aDry + iWet*aR)
endin
</CsInstruments>
<CsScore>
f 1 0 -3000 -7    0 3000 -60
f 2 0 -3000 -7  .95 3000 .2

;   cue  run   ms  wet trim  mode
i1   0   2     0   0.000000   0  ; dry
i1   2   4.5   0   0.702047   0  ; mono return
i1   6.5 4.5   .4  0.656419   0  ; narrow jitter
i1  11   4.5  1.7  0.525437   0  ; Hann jitter
i1  15.5 4.5  1.7  0.580640   1  ; filtered cross-mixing
i1  20   4.5  6.7  0.561115   0  ; very wide jitter
i1  24.5 4.5   0   0.583628  -1  ; independent stereo EDVN
e
</CsScore>
</CsoundSynthesizer>
