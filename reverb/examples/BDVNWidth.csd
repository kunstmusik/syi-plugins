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
  else
    ; p4 selects a width curve indexed by time since each input sample.
    aL, aR = bdvnverb(aSend, 4, 1, 2, 2200, 101, 1.7, p6, p4)
  endif
  out(aDry + iWet*aL, aDry + iWet*aR)
endin
</CsInstruments>
<CsScore>
; Slow initial decay keeps the width changes audible.
f 1 0 -4000 -7    0 2000 -8 2000 -60
f 2 0 -4000 -7  .95 4000 .3
; Width as a fraction of 1.7 ms. Each segment length is in milliseconds.
f 3 0 -4000 -7  0 250 0 1250 1 2500 1
f 4 0 -4000 -7  1 250 1 1250 0 2500 0
; Eight cycles over four seconds
f 5 0 4096 -9  8 .5 270  0 .5 90

;   cue   run  curve wet trim  mode
i1   0    2     0    0.000000   0  ; dry
i1   2    5.5   0    0.495738   0  ; static full width
i1   7.5  5.5   3    0.512172   0  ; widening
i1  13    5.5   4    0.479068   0  ; collapsing
i1  18.5  5.5   5    0.513122   0  ; 2 Hz
i1  24    5.5   3    0.527391   1  ; widening by filtered cross-mixing
e
</CsScore>
</CsoundSynthesizer>
