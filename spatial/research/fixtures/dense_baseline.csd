<CsoundSynthesizer>
<CsOptions>
-d -m128 --sample-accurate
</CsOptions>
<CsInstruments>
; Standalone legacy counterpart to dense.csd. Run from the repository root.
; csound -j1 -o dense-baseline.wav spatial/research/fixtures/dense_baseline.csd
; csound -j4 -n --omacro:DENSE_CONTROL=2 spatial/research/fixtures/dense_baseline.csd

sr = 48000
ksmps = 10
nchnls = 2
0dbfs = 1

; 0: direct values, 1: named channels, 2: a scheduled producer with named channels.
#ifndef DENSE_CONTROL
#define DENSE_CONTROL #0#
#end
; 0: bypass, 1: linear Doppler, 2: 1024-point write interpolation.
#ifndef DENSE_DOPPLER
#define DENSE_DOPPLER #1#
#end
; Per-grain stereo reverb, mixed into that grain's spatial position.
#ifndef DENSE_LOCAL_REVERB
#define DENSE_LOCAL_REVERB #1#
#end

giControl = $DENSE_CONTROL
giDoppler = $DENSE_DOPPLER
giLocalReverb = $DENSE_LOCAL_REVERB
giSine ftgen 0, 0, 8192, 10, 1
giunit = 1.75
zakinit 17, 1

; Legacy third-order ACN/SN3D and early reflections by Jan Jacob Hofmann.
; The reflection angle and axis corrections match check_reflections.py.
opcode Ambix_Encoding_High_Order_zak,0,akki

  asig, kA, kE, iorder xin

  ; ZERO ORDER ****************************************************************
  aY0_0 = asig ; ACN-channel 0 (W)
  zawm aY0_0, 0 ; rewrite and mix zak-location 0 with ACN-cannel 0 (W)

  if iorder = 0 goto exit ; go to end for 0th order encoding only

  ; DEGREE - RADIANT CONVERSION
  kA = kA * ($M_PI / 180) ; convert 0-360 degrees to radiant-expression
  kE = kE * ($M_PI / 180) ; convert 0-90 degrees to radiant-expression

  ; FIRST ORDER ****************************************************************
  ksinkA = sin(kA) ; calculate sin(kA) and write it to a variable
  kcoskA = cos(kA) ; calculate cos(kA) and write it to a variable
  ksinkE = sin(kE) ; calculate sin(kE) and write it to a variable
  kcoskE = cos(kE) ; calculate cos(kE) and write it to a variable

  ; calculation of coefficient
  kY1_neg_1 = ksinkA * kcoskE ; coefficient Y1_-1 (Y)
  kY1_0 = ksinkE ; coefficient Y1_0 (Z)
  kY1_1 = kcoskA * kcoskE ; coefficient Y1_1 (X)

  ; application of coefficient onto audio
  aY1_neg_1 = asig * kY1_neg_1 ; ACN-channel 1 (Y)
  aY1_0 = asig * kY1_0 ; ACN-channel 2 (Z)
  aY1_1 = asig * kY1_1 ; ACN-channel 3 (X)

  ; writing ACN-channels to stream
  zawm aY1_neg_1, 1 ; rewrite and mix zak-location 1 with ACN-cannel 1 (Y)
  zawm aY1_0, 2 ; rewrite and mix zak-location 2 with ACN-cannel 2 (Z)
  zawm aY1_1, 3 ; rewrite and mix zak-location 3 with ACN-cannel 3 (X)

  if iorder = 1 goto exit ; go to end for 1st order encoding only

  ; SECOND ORDER ****************************************************************
  ksin2kA = sin(2 * kA) ; calculate sin(2 * kA) and write it to a variable
  ksin2kE = sin(2 * kE) ; calculate sin(2 * kE) and write it to a variable
  kcos2kA = cos(2 * kA) ; calculate cos(2 * kA) and write it to a variable

  ksinkE2 = ksinkE^2 ; calculate (sin(kE))^2 and write it to a variable
  kcoskE2 = kcoskE^2 ; calculate (cos(kE))^2 and write it to a variable

  ; calculation of coefficient
  ; sqrt(3/4) = 0.866025404
  kY2_neg_2 = 0.866025404 * ksin2kA * kcoskE2 ; coefficient Y2_-2 (V)
  kY2_neg_1 = 0.866025404 * ksinkA * ksin2kE ; coefficient Y2_-1 (T)
  kY2_0 = 0.5 * (3 * ksinkE2 -1) ; coefficient Y2_0 (R)
  kY2_1 = 0.866025404 * kcoskA * ksin2kE ; coefficient Y2_1 (S)
  kY2_2 = 0.866025404 * kcos2kA * kcoskE2 ; coefficient Y2_2 (U)

  ; application of coefficient onto audio
  aY2_neg_2 = asig * kY2_neg_2 ; ACN-channel 4 (V)
  aY2_neg_1 = asig * kY2_neg_1 ; ACN-channel 5 (T)
  aY2_0 = asig * kY2_0 ; ACN-channel 6 (R)
  aY2_1 = asig * kY2_1 ; ACN-channel 7 (S)
  aY2_2 = asig * kY2_2 ; ACN-channel 8 (U)

  ; writing ACN-channels to stream
  zawm aY2_neg_2, 4 ; rewrite and mix zak-location 4 with ACN-cannel 4 (V)
  zawm aY2_neg_1, 5 ; rewrite and mix zak-location 5 with ACN-cannel 5 (T)
  zawm aY2_0, 6 ; rewrite and mix zak-location 6 with ACN-cannel 6 (R)
  zawm aY2_1, 7 ; rewrite and mix zak-location 7 with ACN-cannel 7 (S)
  zawm aY2_2, 8 ; rewrite and mix zak-location 8 with ACN-cannel 8 (U)

  if iorder = 2 goto exit ; go to end for 2nd order encoding only

  ; THIRD ORDER ****************************************************************
  ksin3kA = sin(3 * kA) ; calculate sin(3 * kA) and write it to a variable
  kcos3kA = cos(3 * kA) ; calculate cos(3 * kA) and write it to a variable

  kcoskE3 = kcoskE^3 ; calculate (cos(kE))^3 and write it to a variable

  ; calculation of coefficient
  ; sqrt(5/8) = 0.790569415
  ; sqrt(15/4) = 1.936491673
  ; sqrt(3/8) = 0.612372436
  kY3_neg_3 = 0.790569415 * ksin3kA * kcoskE3 ; coefficient Y3_-3 (Q)
  kY3_neg_2 = 1.936491673 * ksin2kA * ksinkE * kcoskE2 ; coefficient Y3_-2 (O)
  kY3_neg_1 = 0.612372436 * ksinkA * kcoskE * (5 * ksinkE2 - 1) ; coefficient Y3_-1 (M)
  kY3_0 = 0.5 * ksinkE * (5 * ksinkE2 - 3) ; coefficient Y3_0 (K)
  kY3_1 = 0.612372436 * kcoskA * kcoskE * (5 * ksinkE2 - 1) ; coefficient Y3_1 (L)
  kY3_2 = 1.936491673 * kcos2kA * ksinkE * kcoskE2 ; coefficient Y3_2 (N)
  kY3_3 = 0.790569415 * kcos3kA * kcoskE3 ; coefficient Y3_3 (P)

  ; application of coefficient onto audio
  aY3_neg_3 = asig * kY3_neg_3 ; ACN-channel 9 (Q)
  aY3_neg_2 = asig * kY3_neg_2 ; ACN-channel 10 (O)
  aY3_neg_1 = asig * kY3_neg_1 ; ACN-channel 11 (M)
  aY3_0 = asig * kY3_0 ; ACN-channel 12 (K)
  aY3_1 = asig * kY3_1 ; ACN-channel 13 (L)
  aY3_2 = asig * kY3_2 ; ACN-channel 14 (N)
  aY3_3 = asig * kY3_3 ; ACN-channel 15 (P)

  ; writing ACN-channels to stream
  zawm aY3_neg_3, 9 ; rewrite and mix zak-location 9 with ACN-cannel 9 (Q)
  zawm aY3_neg_2, 10 ; rewrite and mix zak-location 10 with ACN-cannel 10 (O)
  zawm aY3_neg_1, 11 ; rewrite and mix zak-location 11 with ACN-cannel 11 (M)
  zawm aY3_0, 12 ; rewrite and mix zak-location 12 with ACN-cannel 12 (K)
  zawm aY3_1, 13 ; rewrite and mix zak-location 13 with ACN-cannel 13 (L)
  zawm aY3_2, 14 ; rewrite and mix zak-location 14 with ACN-cannel 14 (N)
  zawm aY3_3, 15 ; rewrite and mix zak-location 15 with ACN-cannel 15 (P)

  if iorder = 3 goto exit ; go to end for 3rd order encoding only
exit:
endop

opcode Diff_Reflection,0,akkkkkkiiiiii

  ; INPUT
  asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall, iref xin ; polar and carthesian coordinates of source in radians,
  ; difference of source and wall
  ; wall
  ; number of reflection
  iorder = (iorder > 3 ? 3 : iorder) ; encode diffuse reflection only up to 3rd order

  ; calculation of points of reflection
  ; frontwall= 1
  ; backwall = 2
  ; left sidewall = 3
  ; right sidewall = 4
  ; ceiling = 5
  ; floor = 6

  krefx = ( iref = 1 || iref = 2 ? iwall : kx) ; assigning a position of the reflection at the x-axis

  krefy = ( iref = 3 || iref = 4 ? iwall : ky) ; assigning a position of the reflection at the y-axis

  krefz = ( iref = 5 || iref = 6 ? iwall : kz) ; assigning a position of the reflection at the z-axis

  ; A, E, D - calculation of the reflecting point
  kDref = sqrt(krefx^2 + krefy^2 + krefz^2) ; calculates the distance of the reflection

  kEref = taninv2(krefz, sqrt(krefx^2 + krefy^2))
  kAref = taninv2(krefy, krefx)
  kAref = (kAref <= 0 ? kAref + 2 * $M_PI : kAref)
  kDdiff = sqrt((kx - krefx)^2 + (ky-krefy)^2 + (kz - krefz)^2 ) ; calculation of the difference of kreflection and ksound
  kDist = kDdiff + kDref ; distance sourcesurface + distance surface listener
  kDistrev = 1 / kDist ; reciprocal of kDist
  kDmtr = kDist * giunit ; calculation of difference in meters
  kdel = kDmtr / 0.345 ; calculation of the delaytime [ms]

  ; reflection behind the source
  kAdist = abs(kA - kAref)
  kEdist = abs(kE - kEref)
  kAdist = (kAdist > (2 * $M_PI) ? kAdist - (2 * $M_PI) : kAdist) ; reduces the angle kAdist to values between 0 and 6,2831
  kmute = kAdist + kEdist
  kmute = ( kmute < ($M_PI / 2) ? sin (kmute) : 1) ; if the reflection gets behind the source, it is muted

  ; calculation of attenuation (gain of delay)
  kgain = kDistrev * idamp * kmute ; gain of early reflection according calculation of attenuation

  ; FILTERING UNIT
  kDdiff = ( kDdiff < 0.05 ? 0.05 : kDdiff) ; limit the distance source reflection
  klfboost = (sqrt(1 / kDdiff ) + kD) * ilfboost
  afilt tone asig, sqrt(kDistrev) * sr ; filtering of high frequencies according to distance
  afilt pareq afilt, 174, klfboost, 0.7071, 1 ; boosting low frequencies for souces near the wall
  afilt balance afilt, asig ; balancing the output

  ; REINIT-PASS
  ktrig init 1 ; initialize trigger for reinit-pass

  if ktrig == 1 then ; at first k-cycle ...
  reinit cycle ; start reinit-pass from label "cycle"
  endif
  ktrig = 0 ; avoid repeating this every k-cycle

cycle: ; start of (re)init pass
  idel = i(kdel) ; convert kdel to i-time for portk
  kdel portk kdel, .1 , idel ; smoothen kdel for the use in vdelay3 - else clicks might occur due to discontinueties of the coodinate trajectory

  ; REFLECTING UNIT
  adel interp kdel, 0, 1 ; converting delaytime to a-rate
  rireturn ; end of (re)init pass
  asigref vdelay3 afilt, adel, 200 ; creating a reflection
  asigref = asigref * kgain ; assigning a gain

  ; ENCODING UNIT

  ; RADIANT - DEGREE CONVERSION
  kAref = kAref * (180 / $M_PI) ; convert angle from radiant to degree
  kEref = kEref * (180 / $M_PI) ; convert elevation from radiant to degree

  ; ENCODING 2nd/3rd ORDER + ZAK-WRITING UNIT

  ; ******************************************************************************
  ; ENCODING + OUTPUT UNIT
  ; ******************************************************************************

  Ambix_Encoding_High_Order_zak asigref, kAref, kEref, iorder

endop

opcode Diffuse_Early_Reflections_zak,0,akkkiiiiiiii

  ; ifrontwall - position of frontwall at the x-axis
  ; isidewall - position of sidewall at the y-axis
  ; iceiling - height of the ceiling measured from the zero-point of the coordinate-system
  ; idamp - damping factor of the reflecting surface (gain of reverb)
  ; ihighdamp - absorbtion characteristics of the wall in respect to high frequencies: frequencies above ihighdamp get filtered out
  ; ilfboost - low frequency boost for sources near a wall
  ; imethod - method of encoding
  ; iorder - order of Ambisonic encoding

  ; TRAJECTORY AND SIGNAL READ IN
  asig, kA, kE, kD, ifrontwall, isidewall, iceiling, idamp, ihighdamp, ilfboost, imethod, iorder xin

  ; DEGREE - RADIANT CONVERSION
  kA = kA * ($M_PI / 180) ; convert 0-360 degrees to radiant-expression
  kE = kE * ($M_PI / 180) ; convert 0-90 degrees to radiant-expression

  kA = (kA < 0 ? kA + 2 * $M_PI : kA) ; prevent negative angle kA
  kA = (kA > 2 * $M_PI ? kA - 2 * $M_PI : kA) ; prevent angle kA > 360

  ; Polar converter -source as cartesian representation
  kx = kD * cos(kA) * cos(kE) ; position of sound in kartesian coordinates
  ky = kD * sin(kA) * cos(kE) ; position of sound in kartesian coordinates
  kz = kD * sin(kE) ; position of sound in kartesian coordinates

  asig tone asig, ihighdamp ; filtering of high frequencies due to absorbtion characteristics of the wall

  iwall1 = ifrontwall ; assign distance of the wall
  iwall2 = -ifrontwall ; assign distance of the wall
  iwall3 = isidewall ; assign distance of the wall
  iwall4 = -isidewall ; assign distance of the wall
  iwall5 = iceiling ; assign distance of the wall
  iwall6 = -iceiling ; assign distance of the wall

  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall1, 1
  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall2, 2
  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall3, 3
  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall4, 4
  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall5, 5
  Diff_Reflection asig, kA, kE, kD, kx, ky, kz, idamp, ilfboost, imethod, iorder, iwall6, 6

endop

opcode Spec_Reflection,0,akkkkkkiiiiii

  ; input
  asig, kA, kE, kx, ky, kz, kdiff, idamp, ilfboost, imethod, iorder, iwall, iref xin ; polar and carthesian coordinates of source in raqdians,
  ; difference of source and wall
  ; wall
  ; number of reflection

  ; calculation of points of reflection
  iwallabs = abs(iwall) ; absolute value of iwall
  ksum = iwallabs + abs(kdiff) ; distance source - wall - listener (x,y or z-component)

  ; assignment of x-,y-,z- component at the wall
  ; frontwall = 1
  ; backwall = 2
  ; left sidewall = 3
  ; right sidewall = 4
  ; ceiling = 5
  ; floor = 6

  krefx = ( iref = 1 || iref = 2 ? iwall : (kx/ ksum ) * iwallabs) ; assigning a position of the reflection at the x-axis

  krefy = ( iref = 3 || iref = 4 ? iwall : (ky/ ksum ) * iwallabs) ; assigning a position of the reflection at the y-axis

  krefz = ( iref = 5 || iref = 6 ? iwall : (kz/ ksum ) * iwallabs) ; assigning a position of the reflection at the z-axis

  ; A, E, D - calculation of the reflecting point
  kDref = sqrt (krefx^2 + krefy^2 + krefz^2) ; calculates the distance of the reflection
  kEref = taninv2(krefz, sqrt(krefx^2 + krefy^2))
  kAref = taninv2(krefy, krefx)
  kAref = (kAref <= 0 ? kAref + 2 * $M_PI : kAref)
  kDdiff = sqrt((kx - krefx)^2 + (ky - krefy)^2 + (kz - krefz)^2) ; calculation of the difference of kreflection and ksound
  kDist = kDdiff + kDref ; distance sourcesurface + distance surface listener
  kDistrev = 1 / kDist ; reciprocal of kDist
  kDmtr = kDist * giunit ; calculation of difference in meters
  kdel = kDmtr / 0.345 ; calculation of the delaytime [ms]

  ; reflection behind the source
  kAdist = abs(kA - kAref) ; distance of angle between source and reflection
  kEdist = abs(kE - kEref) ; distance of elevation between source and reflection
  kAdist = (kAdist > (2 * $M_PI) ? kAdist - (2 * $M_PI) : kAdist) ; reduces the angle kAdist to values between 0 and 6,2831
  kmute = kAdist + kEdist
  kmute = (kmute < ($M_PI / 2) ? sin (kmute) : 1) ; if the reflection gets behind the source, it is muted

  ; calculation of attenuation (gain of delay)
  kgain = kDistrev * idamp * kmute ; gain of early reflection according calculation of attenuation

  ; FILTERING UNIT
  kDdiff = ( kDdiff < 0.05 ? 0.05 : kDdiff) ; limit the distance source - reflection
  klfboost = sqrt(1 / kDdiff) * ilfboost
  afilt tone asig, sqrt(kDistrev) * sr ; filtering of high frequencies due to absorbtion characteristics of the air
  ; according to distance
  afilt pareq afilt, 174, klfboost, 0.7071, 1 ; boosting low frequencies for souces near the wall
  afilt balance afilt, asig ; balancing the output

  ; REINIT-PASS
  ktrig init 1 ; initialize trigger for reinit-pass

  if ktrig == 1 then ; at first k-cycle ...
  reinit cycle ; start reinit-pass from label "cycle"
  endif
  ktrig = 0 ; avoid repeating this every k-cycle

cycle: ; start of (re)init pass
  idel = i(kdel) ; convert kdel to i-time for portk
  kdel portk kdel, .1 , idel ; smoothen kdel for the use in vdelay3 - else clicks might occur due to discontinueties of the coodinate trajectory

  ; REFLECTING UNIT
  adel interp kdel, 0, 1 ; converting delaytime to a-rate
  rireturn ; end of (re)init pass
  asigref vdelay3 afilt, adel, 200 ; creating a reflection
  asigref = asigref * kgain ; assigning a gain

  ; ENCODING UNIT

  ; RADIANT - DEGREE CONVERSION
  kAref = kAref * (180 / $M_PI) ; convert angle from radiant to degree
  kEref = kEref * (180 / $M_PI) ; convert elevation from radiant to degree

  ; ENCODING 2nd/3rd ORDER + ZAK-WRITING UNIT

  ; ******************************************************************************
  ; ENCODING + OUTPUT UNIT
  ; ******************************************************************************

  Ambix_Encoding_High_Order_zak asigref, kAref, kEref, iorder

endop

opcode Specular_Early_Reflections_zak,0,akkkiiiiiiii

  ; ifrontwall - position of frontwall at the x-axis
  ; isidewall - position of sidewall at the y-axis
  ; iceiling - height of the ceiling measured from the zero-point of the coordinate-system
  ; imethod - method of encoding
  ; iorder - order of Ambisonic encoding

  asig, kA, kE, kD, ifrontwall, isidewall, iceiling, idamp, ihighdamp, ilfboost, imethod, iorder xin

  ; DEGREE - RADIANT CONVERSION
  kA = kA * ($M_PI / 180) ; convert 0-360 degrees to radiant-expression
  kE = kE * ($M_PI / 180) ; convert 0-90 degrees to radiant-expression

  kA = (kA < 0 ? kA + 2 * $M_PI : kA) ; prevent negative angle kA
  kA = (kA > 2 * $M_PI ? kA - 2 * $M_PI : kA) ; prevent angle kA > 360

  ; Polar converter -source as cartesian representation
  kx = kD * cos(kA) * cos(kE) ; convert polar to carthesian representation
  ky = kD * sin(kA) * cos(kE) ; convert polar to carthesian representation
  kz = kD * sin(kE) ; convert polar to carthesian representation

  iwall1 = ifrontwall ; assign distance of the wall
  iwall2 = -ifrontwall ; assign distance of the wall
  iwall3 = isidewall ; assign distance of the wall
  iwall4 = -isidewall ; assign distance of the wall
  iwall5 = iceiling ; assign distance of the wall
  iwall6 = -iceiling ; assign distance of the wall

  kdiff1 = iwall1 - kx ; distance of reflection to the frontwall
  kdiff2 = iwall2 - kx ; distance of reflection to the backwall
  kdiff3 = iwall3 - ky ; distance of reflection to the left sidewall
  kdiff4 = iwall4 - ky ; distance of reflection to the right sidewall
  kdiff5 = iwall5 - kz ; distance of reflection to the ceiling
  kdiff6 = iwall6 - kz ; distance of reflection to the floor

  asig tone asig, ihighdamp ; filtering of high frequencies due to absorbtion characteristics of the wall

  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff1, idamp, ilfboost, imethod, iorder, iwall1, 1
  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff2, idamp, ilfboost, imethod, iorder, iwall2, 2
  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff3, idamp, ilfboost, imethod, iorder, iwall3, 3
  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff4, idamp, ilfboost, imethod, iorder, iwall4, 4
  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff5, idamp, ilfboost, imethod, iorder, iwall5, 5
  Spec_Reflection asig, kA, kE, kx, ky, kz, kdiff6, idamp, ilfboost, imethod, iorder, iwall6, 6

endop

; The direct path interpolates the same gains over each active block.
opcode DenseDirectEncode(asig:a, kA:k, kE:k):void

  ; ZERO ORDER ****************************************************************
  aY0_0 = asig ; ACN-channel 0 (W)
  zawm aY0_0, 0 ; rewrite and mix zak-location 0 with ACN-cannel 0 (W)


  ; DEGREE - RADIANT CONVERSION
  kA = kA * ($M_PI / 180) ; convert 0-360 degrees to radiant-expression
  kE = kE * ($M_PI / 180) ; convert 0-90 degrees to radiant-expression

  ; FIRST ORDER ****************************************************************
  ksinkA = sin(kA) ; calculate sin(kA) and write it to a variable
  kcoskA = cos(kA) ; calculate cos(kA) and write it to a variable
  ksinkE = sin(kE) ; calculate sin(kE) and write it to a variable
  kcoskE = cos(kE) ; calculate cos(kE) and write it to a variable

  ; calculation of coefficient
  kY1_neg_1 = ksinkA * kcoskE ; coefficient Y1_-1 (Y)
  kY1_0 = ksinkE ; coefficient Y1_0 (Z)
  kY1_1 = kcoskA * kcoskE ; coefficient Y1_1 (X)

  ; application of coefficient onto audio
  aGainY1_neg_1 interp kY1_neg_1, 0, 1
  aY1_neg_1 = asig * aGainY1_neg_1 ; ACN-channel 1 (Y)
  aGainY1_0 interp kY1_0, 0, 1
  aY1_0 = asig * aGainY1_0 ; ACN-channel 2 (Z)
  aGainY1_1 interp kY1_1, 0, 1
  aY1_1 = asig * aGainY1_1 ; ACN-channel 3 (X)

  ; writing ACN-channels to stream
  zawm aY1_neg_1, 1 ; rewrite and mix zak-location 1 with ACN-cannel 1 (Y)
  zawm aY1_0, 2 ; rewrite and mix zak-location 2 with ACN-cannel 2 (Z)
  zawm aY1_1, 3 ; rewrite and mix zak-location 3 with ACN-cannel 3 (X)


  ; SECOND ORDER ****************************************************************
  ksin2kA = sin(2 * kA) ; calculate sin(2 * kA) and write it to a variable
  ksin2kE = sin(2 * kE) ; calculate sin(2 * kE) and write it to a variable
  kcos2kA = cos(2 * kA) ; calculate cos(2 * kA) and write it to a variable

  ksinkE2 = ksinkE^2 ; calculate (sin(kE))^2 and write it to a variable
  kcoskE2 = kcoskE^2 ; calculate (cos(kE))^2 and write it to a variable

  ; calculation of coefficient
  ; sqrt(3/4) = 0.866025404
  kY2_neg_2 = 0.866025404 * ksin2kA * kcoskE2 ; coefficient Y2_-2 (V)
  kY2_neg_1 = 0.866025404 * ksinkA * ksin2kE ; coefficient Y2_-1 (T)
  kY2_0 = 0.5 * (3 * ksinkE2 -1) ; coefficient Y2_0 (R)
  kY2_1 = 0.866025404 * kcoskA * ksin2kE ; coefficient Y2_1 (S)
  kY2_2 = 0.866025404 * kcos2kA * kcoskE2 ; coefficient Y2_2 (U)

  ; application of coefficient onto audio
  aGainY2_neg_2 interp kY2_neg_2, 0, 1
  aY2_neg_2 = asig * aGainY2_neg_2 ; ACN-channel 4 (V)
  aGainY2_neg_1 interp kY2_neg_1, 0, 1
  aY2_neg_1 = asig * aGainY2_neg_1 ; ACN-channel 5 (T)
  aGainY2_0 interp kY2_0, 0, 1
  aY2_0 = asig * aGainY2_0 ; ACN-channel 6 (R)
  aGainY2_1 interp kY2_1, 0, 1
  aY2_1 = asig * aGainY2_1 ; ACN-channel 7 (S)
  aGainY2_2 interp kY2_2, 0, 1
  aY2_2 = asig * aGainY2_2 ; ACN-channel 8 (U)

  ; writing ACN-channels to stream
  zawm aY2_neg_2, 4 ; rewrite and mix zak-location 4 with ACN-cannel 4 (V)
  zawm aY2_neg_1, 5 ; rewrite and mix zak-location 5 with ACN-cannel 5 (T)
  zawm aY2_0, 6 ; rewrite and mix zak-location 6 with ACN-cannel 6 (R)
  zawm aY2_1, 7 ; rewrite and mix zak-location 7 with ACN-cannel 7 (S)
  zawm aY2_2, 8 ; rewrite and mix zak-location 8 with ACN-cannel 8 (U)


  ; THIRD ORDER ****************************************************************
  ksin3kA = sin(3 * kA) ; calculate sin(3 * kA) and write it to a variable
  kcos3kA = cos(3 * kA) ; calculate cos(3 * kA) and write it to a variable

  kcoskE3 = kcoskE^3 ; calculate (cos(kE))^3 and write it to a variable

  ; calculation of coefficient
  ; sqrt(5/8) = 0.790569415
  ; sqrt(15/4) = 1.936491673
  ; sqrt(3/8) = 0.612372436
  kY3_neg_3 = 0.790569415 * ksin3kA * kcoskE3 ; coefficient Y3_-3 (Q)
  kY3_neg_2 = 1.936491673 * ksin2kA * ksinkE * kcoskE2 ; coefficient Y3_-2 (O)
  kY3_neg_1 = 0.612372436 * ksinkA * kcoskE * (5 * ksinkE2 - 1) ; coefficient Y3_-1 (M)
  kY3_0 = 0.5 * ksinkE * (5 * ksinkE2 - 3) ; coefficient Y3_0 (K)
  kY3_1 = 0.612372436 * kcoskA * kcoskE * (5 * ksinkE2 - 1) ; coefficient Y3_1 (L)
  kY3_2 = 1.936491673 * kcos2kA * ksinkE * kcoskE2 ; coefficient Y3_2 (N)
  kY3_3 = 0.790569415 * kcos3kA * kcoskE3 ; coefficient Y3_3 (P)

  ; application of coefficient onto audio
  aGainY3_neg_3 interp kY3_neg_3, 0, 1
  aY3_neg_3 = asig * aGainY3_neg_3 ; ACN-channel 9 (Q)
  aGainY3_neg_2 interp kY3_neg_2, 0, 1
  aY3_neg_2 = asig * aGainY3_neg_2 ; ACN-channel 10 (O)
  aGainY3_neg_1 interp kY3_neg_1, 0, 1
  aY3_neg_1 = asig * aGainY3_neg_1 ; ACN-channel 11 (M)
  aGainY3_0 interp kY3_0, 0, 1
  aY3_0 = asig * aGainY3_0 ; ACN-channel 12 (K)
  aGainY3_1 interp kY3_1, 0, 1
  aY3_1 = asig * aGainY3_1 ; ACN-channel 13 (L)
  aGainY3_2 interp kY3_2, 0, 1
  aY3_2 = asig * aGainY3_2 ; ACN-channel 14 (N)
  aGainY3_3 interp kY3_3, 0, 1
  aY3_3 = asig * aGainY3_3 ; ACN-channel 15 (P)

  ; writing ACN-channels to stream
  zawm aY3_neg_3, 9 ; rewrite and mix zak-location 9 with ACN-cannel 9 (Q)
  zawm aY3_neg_2, 10 ; rewrite and mix zak-location 10 with ACN-cannel 10 (O)
  zawm aY3_neg_1, 11 ; rewrite and mix zak-location 11 with ACN-cannel 11 (M)
  zawm aY3_0, 12 ; rewrite and mix zak-location 12 with ACN-cannel 12 (K)
  zawm aY3_1, 13 ; rewrite and mix zak-location 13 with ACN-cannel 13 (L)
  zawm aY3_2, 14 ; rewrite and mix zak-location 14 with ACN-cannel 14 (N)
  zawm aY3_3, 15 ; rewrite and mix zak-location 15 with ACN-cannel 15 (P)

endop

opcode Spatial_Global_Reverb_2_0,aaaaaaaaaaaaaaaaaaaaaa,aiii

  ; 12 delay line FDN reverb, with feedback matrix based upon
  ; physical modeling scattering junction of 22 lossless waveguides
  ; of equal characteristic impedance. Based on Julius O. Smith III,
  ; "A New Approach to Digital Reverberation using Closed Waveguide
  ; Networks," Proceedings of the International Computer Music
  ; Conference 1985, p. 47-53 (also available as a seperate
  ; publication from CCRMA), as well as some more recent papers by
  ; Smith and others.
  ;
  ; Coded by Sean Costello, October 1999/ modified by Jan Jacob Hofmann April 2023
  ; Note: arevsig is the global input to the reverb.

  setksmps 1 ; seting ksmps to 1 as feedback lines are used

  arevsig, irvbdecay, irandpchmod, icutofffreq xin

  afilt1 init 0
  afilt2 init 0
  afilt3 init 0
  afilt4 init 0
  afilt5 init 0
  afilt6 init 0
  afilt7 init 0
  afilt8 init 0
  afilt9 init 0
  afilt10 init 0
  afilt11 init 0
  afilt12 init 0
  afilt13 init 0
  afilt14 init 0
  afilt15 init 0
  afilt16 init 0
  afilt17 init 0
  afilt18 init 0
  afilt19 init 0
  afilt20 init 0
  afilt21 init 0
  afilt22 init 0

  ; Delay times chosen to be prime numbers.
  ; Works with sr=44100/ sr=48000 ONLY. If you wish to
  ; use a different delay time, find some new
  ; prime numbers that will give roughly the
  ; same delay times for the new sampling rate.
  ; Or adjust to taste.

  if sr = 48000 goto delaytime48000
  if sr = 96000 goto delaytime96000

  ; delaytime chosen for sr = 44100 (primenumber/sr)
  idel1 = (1237.000/sr)
  idel2 = (1381.000/sr)
  idel3 = (1609.000/sr)
  idel4 = (1777.000/sr)
  idel5 = (1951.000/sr)
  idel6 = (2063.000/sr)
  idel7 = (1069.000/sr)
  idel8 = ( 967.000/sr)
  idel9 = (1889.000/sr)
  idel10 = (1693.000/sr)
  idel11 = (1453.000/sr)
  idel12 = (1291.000/sr)
  idel13 = (1361.000/sr)
  idel14 = (1499.000/sr)
  idel15 = (1753.000/sr)
  idel16 = (1163.000/sr)
  idel17 = (1051.000/sr)
  idel18 = (1409.000/sr)
  idel19 = (1847.000/sr)
  idel20 = (1933.000/sr)
  idel21 = (1303.000/sr)
  idel22 = (1511.000/sr)

  goto contin

delaytime48000: ; delaytime for sr = 48000 (primenumber/sr)

  idel1 = (1361.000/sr)
  idel2 = (1499.000/sr)
  idel3 = (1753.000/sr)
  idel4 = (1933.000/sr)
  idel5 = (2129.000/sr)
  idel6 = (2243.000/sr)
  idel7 = (1163.000/sr)
  idel8 = (1051.000/sr)
  idel9 = (2053.000/sr)
  idel10 = (1693.000/sr)
  idel11 = (1847.000/sr)
  idel12 = (1409.000/sr)
  idel13 = (1237.000/sr)
  idel14 = (1861.000/sr)
  idel15 = (1901.000/sr)
  idel16 = (2063.000/sr)
  idel17 = (2017.000/sr)
  idel18 = (1949.000/sr)
  idel19 = (1103.000/sr)
  idel20 = (1213.000/sr)
  idel21 = (1277.000/sr)
  idel22 = (1801.000/sr)

  goto contin

delaytime96000: ; delaytime for sr = 96000 (primenumber/sr)

  idel1 = (2111.000/sr)
  idel2 = (2141.000/sr)
  idel3 = (2269.000/sr)
  idel4 = (2371.000/sr)
  idel5 = (2467.000/sr)
  idel6 = (2609.000/sr)
  idel7 = (2699.000/sr)
  idel8 = (2797.000/sr)
  idel9 = (2909.000/sr)
  idel10 = (3037.000/sr)
  idel11 = (3169.000/sr)
  idel12 = (3299.000/sr)
  idel13 = (3389.000/sr)
  idel14 = (3517.000/sr)
  idel15 = (3613.000/sr)
  idel16 = (3613.000/sr)
  idel17 = (3719.000/sr)
  idel18 = (3847.000/sr)
  idel19 = (3943.000/sr)
  idel20 = (4073.000/sr)
  idel21 = (4201.000/sr)
  idel22 = (4289.000/sr)

contin:

  igain = irvbdecay ; gain of reverb. Adjust empirically
  ; for desired reverb time. .6 gives
  ; a good small "live" room sound, .8
  ; a small hall, .9 a large hall,
  ; .99 an enormous stone cavern.

  ipitchmod = irandpchmod ; amount of random pitch modulation
  ; for the delay lines. 1 is the "normal"
  ; amount, but this may be too high for
  ; held pitches such as piano tones.
  ; Adjust to taste.

  itone = icutofffreq ; Cutoff frequency of lowpass filters
  ; in feedback loops of delay lines,
  ; in Hz. Lower cutoff frequencies results
  ; in a sound with more high-frequency
  ; damping.

  ; k1-k22 are used to add random pitch modulation to the
  ; delay lines. Helps eliminate metallic overtones
  ; in the reverberated sound.

  k1 randi .001, 3.124, .06
  k2 randi .0011, 3.525, .9
  k3 randi .0017, 1.115, .7
  k4 randi .0006, 3.973, .3
  k5 randi .001, 2.341, .63
  k6 randi .0011, 1.897, .17
  k7 randi .0017, 0.891, .19
  k8 randi .0006, 3.221, .44

  k9 randi .001, 1.891, .88
  k10 randi .0011, 2.317, .95
  k11 randi .0017, 1.091, .36
  k12 randi .0006, 2.821, .41
  k13 randi .0013, 3.441, .13
  k14 randi .0016, 2.562, .81

  k15 randi .0008, 1.855, .15
  k16 randi .0015, 4.193, .61
  k17 randi .0013, 1.644, .29
  k18 randi .0016, 2.433, .55
  k19 randi .0008, 2.333, .83
  k20 randi .0015, 4.281, .33

  k21 randi .0012, 2.665, .27
  k22 randi .0014, 2.741, .22

  ; apj is used to calculate "resultant junction pressure" for
  ; the scattering junction of e.g. 8 lossless waveguides
  ; of equal characteristic impedance. If you wish to
  ; add more delay lines, simply add them to the following
  ; equation, and replace the .25 by 2/N, where N is the
  ; number of delay lines.

  apj sum afilt1, afilt2, afilt3, afilt4, afilt5, afilt6, afilt7, afilt8, afilt9, afilt10, afilt11, afilt12, afilt13, afilt14, afilt15, afilt16, afilt17, afilt18, afilt19, afilt20, afilt21, afilt22
  apj = apj * 0.090909091

  ; delay lines
  adum1 delayr 1
  adel1 deltapi idel1 + k1 * ipitchmod
  delayw arevsig + apj - afilt1

  adum2 delayr 1
  adel2 deltapi idel2 + k2 * ipitchmod
  delayw arevsig + apj - afilt2

  adum3 delayr 1
  adel3 deltapi idel3 + k3 * ipitchmod
  delayw arevsig + apj - afilt3

  adum4 delayr 1
  adel4 deltapi idel4 + k4 * ipitchmod
  delayw arevsig + apj - afilt4

  adum5 delayr 1
  adel5 deltapi idel5 + k5 * ipitchmod
  delayw arevsig + apj - afilt5

  adum6 delayr 1
  adel6 deltapi idel6 + k6 * ipitchmod
  delayw arevsig + apj - afilt6

  adum7 delayr 1
  adel7 deltapi idel7 + k7 * ipitchmod
  delayw arevsig + apj - afilt7

  adum8 delayr 1
  adel8 deltapi idel8 + k8 * ipitchmod
  delayw arevsig + apj - afilt8

  adum9 delayr 1
  adel9 deltapi idel9 + k9 * ipitchmod
  delayw arevsig + apj - afilt9

  adum10 delayr 1
  adel10 deltapi idel10 + k10 * ipitchmod
  delayw arevsig + apj - afilt10

  adum11 delayr 1
  adel11 deltapi idel11 + k11 * ipitchmod
  delayw arevsig + apj - afilt11

  adum12 delayr 1
  adel12 deltapi idel12 + k12 * ipitchmod
  delayw arevsig + apj - afilt12

  adum13 delayr 1
  adel13 deltapi idel13 + k13 * ipitchmod
  delayw arevsig + apj - afilt13

  adum14 delayr 1
  adel14 deltapi idel14 + k14 * ipitchmod
  delayw arevsig + apj - afilt14

  adum15 delayr 1
  adel15 deltapi idel15 + k15 * ipitchmod
  delayw arevsig + apj - afilt15

  adum16 delayr 1
  adel16 deltapi idel16 + k16 * ipitchmod
  delayw arevsig + apj - afilt16

  adum17 delayr 1
  adel17 deltapi idel17 + k17 * ipitchmod
  delayw arevsig + apj - afilt17

  adum18 delayr 1
  adel18 deltapi idel18 + k18 * ipitchmod
  delayw arevsig + apj - afilt18

  adum19 delayr 1
  adel19 deltapi idel19 + k19 * ipitchmod
  delayw arevsig + apj - afilt19

  adum20 delayr 1
  adel20 deltapi idel20 + k20 * ipitchmod
  delayw arevsig + apj - afilt20

  adum21 delayr 1
  adel21 deltapi idel21 + k21 * ipitchmod
  delayw arevsig + apj - afilt21

  adum22 delayr 1
  adel22 deltapi idel22 + k22 * ipitchmod
  delayw arevsig + apj - afilt22

  ; 1st order lowpass filters in feedback-loops of delay lines.

  afilt1 tone adel1 * igain, itone
  afilt2 tone adel2 * igain, itone
  afilt3 tone adel3 * igain, itone
  afilt4 tone adel4 * igain, itone
  afilt5 tone adel5 * igain, itone
  afilt6 tone adel6 * igain, itone
  afilt7 tone adel7 * igain, itone
  afilt8 tone adel8 * igain, itone
  afilt9 tone adel9 * igain, itone
  afilt10 tone adel10 * igain, itone
  afilt11 tone adel11 * igain, itone
  afilt12 tone adel12 * igain, itone
  afilt13 tone adel13 * igain, itone
  afilt14 tone adel14 * igain, itone
  afilt15 tone adel15 * igain, itone
  afilt16 tone adel16 * igain, itone
  afilt17 tone adel17 * igain, itone
  afilt18 tone adel18 * igain, itone
  afilt19 tone adel19 * igain, itone
  afilt20 tone adel20 * igain, itone
  afilt21 tone adel21 * igain, itone
  afilt22 tone adel22 * igain, itone

  xout afilt1, afilt2, afilt3, afilt4, afilt5, afilt6, afilt7, afilt8, afilt9, afilt10, afilt11, afilt12, afilt13, afilt14, afilt15, afilt16, afilt17, afilt18, afilt19, afilt20, afilt21, afilt22 ; output

endop

; Init-time coefficients for the same third-order ACN/SN3D points as dense.csd.
opcode DenseFixedGains(iAz:i, iEl:i):i[]
  iA = iAz * ($M_PI / 180)
  iE = iEl * ($M_PI / 180)
  iS = sin(iE)
  iC = cos(iE)
  iS2 = iS * iS
  iC2 = iC * iC
  iC3 = iC2 * iC
  iA1S = sin(iA)
  iA1C = cos(iA)
  iA2S = sin(2 * iA)
  iA2C = cos(2 * iA)
  iA3S = sin(3 * iA)
  iA3C = cos(3 * iA)
  iSqrt3 = sqrt(3)
  iXY = sqrt(3 / 4) * iC2
  iACN3 = sqrt(3 / 8) * iC * (5 * iS2 - 1)
  iXZ = iSqrt3 * iS * iC
  iACN2 = sqrt(15 / 4) * iS * iC2
  iACN1 = sqrt(5 / 8) * iC3
  iGains[] fillarray 1, iA1S * iC, iS, iA1C * iC, \
                     iXY * iA2S, iXZ * iA1S, 0.5 * (3 * iS2 - 1), iXZ * iA1C, iXY * iA2C, \
                     iACN1 * iA3S, iACN2 * iA2S, iACN3 * iA1S, 0.5 * iS * (5 * iS2 - 3), \
                     iACN3 * iA1C, iACN2 * iA2C, iACN1 * iA3C
  xout(iGains)
endop

; Every call has its own init-time gains for a single wet tap.
opcode DenseProjectTap(aTap:a, iTap:i):void
  iAz = 360 * frac(iTap * 0.381966011250105)
  iEl = -60 + 30 * (iTap % 5)
  iGains[] = DenseFixedGains(iAz, iEl)
  iGains *= 0.26 / sqrt(22)
  zawm aTap * iGains[0], 0
  zawm aTap * iGains[1], 1
  zawm aTap * iGains[2], 2
  zawm aTap * iGains[3], 3
  zawm aTap * iGains[4], 4
  zawm aTap * iGains[5], 5
  zawm aTap * iGains[6], 6
  zawm aTap * iGains[7], 7
  zawm aTap * iGains[8], 8
  zawm aTap * iGains[9], 9
  zawm aTap * iGains[10], 10
  zawm aTap * iGains[11], 11
  zawm aTap * iGains[12], 12
  zawm aTap * iGains[13], 13
  zawm aTap * iGains[14], 14
  zawm aTap * iGains[15], 15
endop

opcode DenseSignal(iId:i, iLength:i):(a,a,a,k,k,k,k,k,k)
  iPhase = frac(iId * 0.618033988749895)
  iDegree = iId % 5
  iSemitone = (iDegree == 0 ? 0 : iDegree == 1 ? 2 : iDegree == 2 ? 4 : iDegree == 3 ? 7 : 9)
  iPitch = cpsmidinn(43 + iSemitone + 12 * (int(iId / 5) % 4))
  kTravel line 0, iLength, 1
  kAngle = 2 * $M_PI * (iPhase + (0.18 + 0.19 * frac(iPhase * 7)) * kTravel)
  kRadius = 3.05 + 0.95 * sin(kAngle * 1.7 + iPhase)
  kX = kRadius * cos(kAngle)
  kY = kRadius * sin(kAngle)
  kZ = 1.1 * sin(kAngle * 1.25)
  kPitch = iPitch * (0.975 + 0.075 * kTravel)
  kGain = 0.82 + 0.18 * sin(kAngle * 2)
  kTone = 0.48 + 0.26 * sin(kAngle * 3)
  kSpace = 0.20 + 0.08 * cos(kAngle)
  aBody oscili 0.095, kPitch, giSine, iPhase
  aAir oscili 0.038, kPitch * (2.11 + 0.35 * iPhase), giSine, frac(iPhase * 2)
  aWindow linseg 0, iLength * 0.11, 1, iLength * 0.18, 0.64, iLength * 0.55, 0, iLength * 0.16, 0
  xout(aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace)
endop

#define DENSE_CHANNEL_NAMES #
  SBody sprintf "dense.%d.body", iId
  SAir sprintf "dense.%d.air", iId
  SWindow sprintf "dense.%d.window", iId
  SX sprintf "dense.%d.x", iId
  SY sprintf "dense.%d.y", iId
  SZ sprintf "dense.%d.z", iId
  SGain sprintf "dense.%d.gain", iId
  STone sprintf "dense.%d.tone", iId
  SSpace sprintf "dense.%d.space", iId
#

#define DENSE_WRITE_CHANNELS #
  chnset aBody, SBody
  chnset aAir, SAir
  chnset aWindow, SWindow
  chnset kX, SX
  chnset kY, SY
  chnset kZ, SZ
  chnset kGain, SGain
  chnset kTone, STone
  chnset kSpace, SSpace
#

instr 1
  ; Two waves overlap for most of the score. Offsets cross ksmps boundaries.
  iWave = 0
  while iWave < p4 do
    iGrain = 0
    while iGrain < 25 do
      iId = 25 * iWave + iGrain
      iStart = (43 + 12000 * iWave + 13 * iGrain) / sr
      if giControl == 2 then
        schedule 10, iStart, 0.5, iId
      endif
      schedule 20, iStart, 0.5, iId
      iGrain += 1
    od
    iWave += 1
  od
endin

; The producer runs before the spatial voice in the scheduled mode.
instr 10
  iId = p4
  aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace = DenseSignal(iId, p3)
  $DENSE_CHANNEL_NAMES
  $DENSE_WRITE_CHANNELS
endin

instr 20
  iId = p4
  if giControl != 2 then
    aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace = DenseSignal(iId, p3)
  endif
  if giControl != 0 then
    $DENSE_CHANNEL_NAMES
    if giControl == 1 then
      $DENSE_WRITE_CHANNELS
    endif
    aBody chnget SBody
    aAir chnget SAir
    aWindow chnget SWindow
    kX chnget SX
    kY chnget SY
    kZ chnget SZ
    kGain chnget SGain
    kTone chnget STone
    kSpace chnget SSpace
  endif

  aSignal = (aBody + aAir * kTone) * aWindow * kGain
  kHorizontal = sqrt(kX * kX + kY * kY)
  kAz = taninv2(kY, kX) * (180 / $M_PI)
  kAz = (kAz < 0 ? kAz + 360 : kAz)
  kEl = taninv2(kZ, kHorizontal) * (180 / $M_PI)
  kDistance = sqrt(kHorizontal * kHorizontal + kZ * kZ)
  if giDoppler == 1 then
    aSignal doppler aSignal, kDistance * 1.75, 0, 345, 6
  elseif giDoppler == 2 then
    aDelay interp kDistance * (1.75 / 345), 0, 1
    aSignal vdelayxw aSignal, aDelay, 0.04, 1024
  endif
  kInverse = 1 / max(1, kDistance)
  aFiltered butterlp aSignal, 22000 * sqrt(kInverse)
  aSignal balance2 aFiltered, aSignal
  Diffuse_Early_Reflections_zak aSignal, kAz, kEl, kDistance, 8, 7, 4, 0.20, 7200, 0, 2, 3
  Specular_Early_Reflections_zak aSignal, kAz, kEl, kDistance, 8, 7, 4, 0.20, 7200, 0, 2, 3

  aSend delay aSignal * sqrt(kInverse) * kSpace, 0.012 + (iId % 7) * 0.001
  zawm aSend * kInverse, 16
  aDirect = aSignal * kInverse
  if giLocalReverb != 0 then
    aLocal = aSend * (1 - kInverse)
    aLeft, aRight reverbsc aLocal, aLocal, 0.73, 7500
    aDirect = aDirect + 0.55 * (aLeft + aRight)
  endif
  DenseDirectEncode(aDirect, kAz, kEl)
endin

instr 90
  iLeft[] = DenseFixedGains(30, 0)
  iRight[] = DenseFixedGains(330, 0)
  iChannel = 0
  while iChannel < 16 do
    iScale = 0.28 / (1 + int(sqrt(iChannel)))
    iLeft[iChannel] = iLeft[iChannel] * iScale
    iRight[iChannel] = iRight[iChannel] * iScale
    iChannel += 1
  od

  aSend zar 16
  aTap00, aTap01, aTap02, aTap03, aTap04, aTap05, aTap06, aTap07, aTap08, aTap09, aTap10, \
    aTap11, aTap12, aTap13, aTap14, aTap15, aTap16, aTap17, aTap18, aTap19, aTap20, aTap21 Spatial_Global_Reverb_2_0 aSend, 0.72, 1, 6300
  DenseProjectTap(aTap00, 0)
  DenseProjectTap(aTap01, 1)
  DenseProjectTap(aTap02, 2)
  DenseProjectTap(aTap03, 3)
  DenseProjectTap(aTap04, 4)
  DenseProjectTap(aTap05, 5)
  DenseProjectTap(aTap06, 6)
  DenseProjectTap(aTap07, 7)
  DenseProjectTap(aTap08, 8)
  DenseProjectTap(aTap09, 9)
  DenseProjectTap(aTap10, 10)
  DenseProjectTap(aTap11, 11)
  DenseProjectTap(aTap12, 12)
  DenseProjectTap(aTap13, 13)
  DenseProjectTap(aTap14, 14)
  DenseProjectTap(aTap15, 15)
  DenseProjectTap(aTap16, 16)
  DenseProjectTap(aTap17, 17)
  DenseProjectTap(aTap18, 18)
  DenseProjectTap(aTap19, 19)
  DenseProjectTap(aTap20, 20)
  DenseProjectTap(aTap21, 21)

  aACN00 zar 0
  aACN01 zar 1
  aACN02 zar 2
  aACN03 zar 3
  aACN04 zar 4
  aACN05 zar 5
  aACN06 zar 6
  aACN07 zar 7
  aACN08 zar 8
  aACN09 zar 9
  aACN10 zar 10
  aACN11 zar 11
  aACN12 zar 12
  aACN13 zar 13
  aACN14 zar 14
  aACN15 zar 15
  aLeft sum aACN00 * iLeft[0], aACN01 * iLeft[1], aACN02 * iLeft[2], aACN03 * iLeft[3], \
      aACN04 * iLeft[4], aACN05 * iLeft[5], aACN06 * iLeft[6], aACN07 * iLeft[7], \
      aACN08 * iLeft[8], aACN09 * iLeft[9], aACN10 * iLeft[10], aACN11 * iLeft[11], \
      aACN12 * iLeft[12], aACN13 * iLeft[13], aACN14 * iLeft[14], aACN15 * iLeft[15]
  aRight sum aACN00 * iRight[0], aACN01 * iRight[1], aACN02 * iRight[2], aACN03 * iRight[3], \
      aACN04 * iRight[4], aACN05 * iRight[5], aACN06 * iRight[6], aACN07 * iRight[7], \
      aACN08 * iRight[8], aACN09 * iRight[9], aACN10 * iRight[10], aACN11 * iRight[11], \
      aACN12 * iRight[12], aACN13 * iRight[13], aACN14 * iRight[14], aACN15 * iRight[15]
  aLeft dcblock2 aLeft
  aRight dcblock2 aRight
  outs aLeft, aRight
  zacl 0, 16
endin
</CsInstruments>
<CsScore>
; A positive integer wave count sets both note count and render duration.
#ifndef DENSE_WAVES
#define DENSE_WAVES #14#
#end
i 1 0 0.01 $DENSE_WAVES
i 90 0 [1 + 0.25 * $DENSE_WAVES]
e
</CsScore>
</CsoundSynthesizer>
