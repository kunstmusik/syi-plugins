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
  ; Same input as Spectral.csd. Listen for the chirp after the snap,
  ; then the resonances left by the fifth and the higher note.
  if timeinsts:k() < 2 then
    aSnap = rand:a(.62, .37) * linseg:a(0, .0005, 1, .042, 0, 1, 0)
    aFifth = poscil:a(.10, 220) + poscil:a(.08, 330) + poscil:a(.04, 880) + poscil:a(.025, 2640)
    aHigh = poscil:a(.12, 554.365) + poscil:a(.06, 1663.095) + poscil:a(.03, 6098.015)
    aSend = aSnap + aFifth*linseg:a(0, .50, 0, .008, 1, .55, .9, .012, 0, 1, 0)
    aSend += aHigh*linseg:a(0, 1.25, 0, .005, 1, .5, .5, .09, 0, 1, 0)
  else
    aSend = 0
  endif

  iDry = .55  ; Set to zero to hear the returns alone after the dry cue.
  if p4 == 0 then
    out(aSend, aSend)
  else
    iLong = table:i(0, 99)
    iPre = table:i(1, 99)
    xtratim(table:i(2, 99))
    iWet = p5 + iLong*(p6 - p5)
    if p4 == 1 then
      aL, aR = reverbsc(aSend, aSend, .8 + .14*iLong, 12000)
    else
      iRT60 = p7*(1 + 1.5*iLong)
      aL, aR = springverb(aSend, iRT60, p8, p9, p10, p11)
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
#define EXTRA # [11*$LONG + .001*$PREDELAY] #
f 99 0 -3 -2 $LONG [.001*$PREDELAY] $EXTRA

; p5 and p6 match complete stereo wet cues for the normal and long runs.
;   cue  run mode   normal    long      RT60 dispersion damping drive travel ms
i1   0    2    0    0.000000  0.000000                                   ; dry
i1   2    6    1    0.960960  0.480416                                   ; reverbsc
b [1*$EXTRA]
i1   8    6    2    1.006725  1.082471   2.5    0     .15   0    40        ; straight
b [2*$EXTRA]
i1  14    6    2    1.226773  1.295264   2.5    .96   .15   0    40        ; drip
b [3*$EXTRA]
i1  20    6    2    0.894121  0.841386   2.5    .96   .15   0    85        ; long travel
b [4*$EXTRA]
i1  26    6    2    1.621507  2.148497   2.5    .96   .93   0    40        ; damped
b [5*$EXTRA]
i1  32    6    2    1.220466  1.278490   2.5    .96   .15   1    40        ; driven
b [6*$EXTRA]
i1  38    6    2    1.034876  1.051632   .95    .36   .48   .28  22        ; small amp
e
</CsScore>
</CsoundSynthesizer>
