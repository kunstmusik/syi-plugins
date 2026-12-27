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

instr 1
  ; Same snap and reed as LushHall.csd and WanderHall.csd.
  aSnap = rand:a(.62, .37) * linseg:a(0, .0005, 1, .042, 0, 1, 0)
  aReed = poscil:a(.09, 196) + poscil:a(.05, 588) + poscil:a(.03, 1372) + poscil:a(.02, 3332)
  aGate = linseg:a(0, .64, 0, .04, 1, .48, .9, .012, 0, 1, 0)
  aSend = aSnap + aReed*aGate

  iDry = .55  ; Set to zero to isolate the returns after the dry reference.
  iLong = table:i(0, 99)
  iPre = table:i(1, 99)
  iSeconds = 3 + 6*iLong
  iWet = p5 + iLong*(p6-p5)
  if p4 == 0 then
    out(aSend, aSend)
  else
    if p4 == 1 then
      aL, aR = dvnverb(aSend, iSeconds, 2200, .5, 101)
    elseif p4 == 2 then
      aL, aR = edvnverb(aSend, iSeconds, 1, 2, 2200, 101)
    elseif p4 == 3 then
      aL, aR = bdvnverb(aSend, iSeconds, 1, 2, 2200, 101, 1.7, 0)
    elseif p4 == 4 then
      aL, aR = scatterverb(aSend, aSend, iSeconds, .6*iSeconds, .45)
    elseif p4 == 5 then
      aL, aR = dplate(aSend, .68 + .20*iLong, .3, .98, .75, .32)
    elseif p4 == 6 then
      aL, aR = lushhall(aSend, aSend, iSeconds, 1.15, .85, .33, .75, 1)
    elseif p4 == 7 then
      aL, aR = wanderhall(aSend, aSend, iSeconds, .15, .65, 1.30, .61, 105, 1)
    elseif p4 == 8 then
      aL, aR = bloomverb(aSend, aSend, iSeconds, .65, .78, .17, .45, 0)
    elseif p4 == 9 then
      aL, aR = spectralverb(aSend, iSeconds, .7, 1, 0, 0, 2048, 101)
    else
      aL, aR = springverb(aSend, iSeconds, .96, .15, 0, 40)
    endif
    if iPre > 0 then
      aL = delay:a(aL, iPre)
      aR = delay:a(aR, iPre)
    endif
    out(iDry*aSend + iWet*aL, iDry*aSend + iWet*aR)
  endif
endin
</CsInstruments>
<CsScore>
; Try --smacro:LONG=1 and --smacro:PREDELAY=80 (milliseconds).
#ifndef LONG
#define LONG #0#
#endif
#ifndef PREDELAY
#define PREDELAY #0#
#endif
#define RUN # [6 + 12*$LONG + .001*$PREDELAY] #
f 99 0 -2 -2 $LONG [.001*$PREDELAY]
f 1 0 -3000 -7    0 3000 -60
f 2 0 -3000 -7  .95 3000 .2

;   cue  run   mode   normal    long
i1   0    2     0    0.000000  0.000000  ; dry
i1   +   $RUN   1    0.104341  0.058041  ; dvnverb
i1   +   $RUN   2    0.542495  0.515717  ; edvnverb
i1   +   $RUN   3    0.506880  0.500082  ; bdvnverb
i1   +   $RUN   4    0.625501  0.636983  ; scatterverb
i1   +   $RUN   5    0.720130  0.527469  ; dplate
i1   +   $RUN   6    0.754962  0.831476  ; lushhall
i1   +   $RUN   7    1.106516  1.293210  ; wanderhall
i1   +   $RUN   8    0.303259  0.161111  ; bloomverb
i1   +   $RUN   9    0.497695  0.507153  ; spectralverb
i1   +   $RUN  10    0.524813  0.538140  ; springverb
e
</CsScore>
</CsoundSynthesizer>
