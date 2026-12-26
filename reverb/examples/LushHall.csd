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
  ; Same mono source as WanderHall.csd. Listen for the top end of the
  ; snap, then the pitch and bass decay when the held tone cuts off.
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
    iBassMult = p7
    iHighDecay = p8
    iModRate = p9
    iModDepth = p10
    iSize = p11
    aL, aR = lushhall(aSend, aSend, iRT60, iBassMult, iHighDecay, iModRate, iModDepth, iSize, iColor)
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
;   cue  dur  color  wet trim  RT60  bass  high  Hz   ms    size
i1   0    2     0    0.000000  3.2   1.15  .85   .33   .75  1     ; dry
i1   2    5     0    1.250545  3.2   1.15  .85   .33   .75  1     ; modern
b [1*$EXTRA]
i1   7    5     1    1.294927  3.2   1.15  .85   .33   .75  1     ; 1980s
b [2*$EXTRA]
i1  12    5     2    1.318264  3.2   1.15  .85   .33   .75  1     ; 1970s

b [3*$EXTRA]
i1  17    4     2    1.408808  1.5   1.20  .50   .19   .25   .62  ; 70s small wood hall
b [4*$EXTRA]
i1  21    6     1    1.739152  3.6   1.05  .80   .60  2.50  1.10  ; 80s wide chorus
b [5*$EXTRA]
i1  27    8     2    1.443773  4.6   1.60  .39   .17  1.10  1.45  ; 70s deep bass hall
b [6*$EXTRA]
i1  35   10     1    1.482751  7.0   1.02  .90   .29  1.90  1.70  ; 80s bright concert hall
e
</CsScore>
</CsoundSynthesizer>
