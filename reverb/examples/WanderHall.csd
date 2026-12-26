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
  ; Same mono source as LushHall.csd. Listen for how long the snap takes
  ; to fill the room, then the stereo movement after the tone cuts off.
  aSnap = rand:a(.62, .37) * linseg:a(0, .0005, 1, .042, 0, 1, 0)
  aReed = poscil:a(.09, 196) + poscil:a(.05, 588) + poscil:a(.03, 1372) + poscil:a(.02, 3332)
  aGate = linseg:a(0, .64, 0, .04, 1, .48, .9, .012, 0, 1, 0)
  aSend = aSnap + aReed*aGate

  iDry = .55  ; Set to zero to isolate the returns after the dry reference.
  iColor = p4
  iWet = p5
  if iWet == 0 then
    out(aSend, aSend)
  else
    iLong = table:i(0, 99)
    iPre = table:i(1, 99)
    xtratim(table:i(2, 99))
    iRT60 = p6*(1+iLong)
    iDamping = p7
    iSpin = p8
    iWander = p9
    iShape = p10
    iSpread = p11
    iSize = p12
    aL, aR = wanderhall(aSend, aSend, iRT60, iDamping, iSpin, iWander, iShape, iSpread, iSize, iColor)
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
#define EXTRA # [15*$LONG + .001*$PREDELAY] #
; Table 99 holds the long switch, delay in seconds and extra time per return.
f 99 0 -3 -2 $LONG [.001*$PREDELAY] $EXTRA

; Color 0 = modern, 1 = 1980s, 2 = 1970s. The first three returns use
; identical hall settings. Each p5 trim matches the complete wet cue.
;   cue  dur  color  wet trim  RT60  damp  spin  wander  shape  spread  size
i1   0    2     0    0.000000  3.2   .15    .65   1.30    .61    105    1     ; dry
i1   2    5     0    1.841775  3.2   .15    .65   1.30    .61    105    1     ; modern
b [1*$EXTRA]
i1   7    5     1    1.952021  3.2   .15    .65   1.30    .61    105    1     ; 1980s
b [2*$EXTRA]
i1  12    5     2    2.025590  3.2   .15    .65   1.30    .61    105    1     ; 1970s

b [3*$EXTRA]
i1  17    4     2    2.303641  1.5   .50    .20    .45    .08     32     .65  ; 70s front row
b [4*$EXTRA]
i1  21    6     1    2.045257  3.6   .20   2.20   4.00    .45    115    1.10  ; 80s fast drift
b [5*$EXTRA]
i1  27    8     2    1.659184  5.2   .48    .48   1.80    .96    380    1.40  ; 70s late swell
b [6*$EXTRA]
i1  35   10     1    1.299887  7.2   .21    .68   3.40    .78    260    1.70  ; 80s slow drift
e
</CsScore>
</CsoundSynthesizer>
