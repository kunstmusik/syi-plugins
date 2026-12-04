<CsoundSynthesizer>
<CsOptions>
-d -m128 --sample-accurate
</CsOptions>
<CsInstruments>
; From the repository root, set the opcode library path to match your build:
; csound --opcode-lib=build/spatial/spatial.dylib -j1 -o dense.wav spatial/research/fixtures/dense.csd
; csound --opcode-lib=build/spatial/spatial.dylib -j4 -n --omacro:DENSE_CONTROL=2 spatial/research/fixtures/dense.csd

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
gaField[] init 16
gaSend[] init 1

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
  kAz, kEl, kDistance spatial_xyz2aed kX, kY, kZ
  if giDoppler == 1 then
    aSignal spatial_doppler aSignal, kDistance * 1.75, 0, 345, 6, 0.04
  elseif giDoppler == 2 then
    aDelay interp kDistance * (1.75 / 345), 0, 1
    aSignal spatial_vdelayxw aSignal, aDelay, 0.04, 1024
  endif
  kInverse = 1 / max(1, kDistance)
  aSignal spatial_distance_filter aSignal, 22000 * sqrt(kInverse)
  spatial_early_ref_mix gaField, aSignal, kAz, kEl, kDistance, 8, 7, 4, 0.20, 7200, 0, 1.75, 3, 2, 0, 5

  aSend delay aSignal * sqrt(kInverse) * kSpace, 0.012 + (iId % 7) * 0.001
  spatial_bus_mix gaSend, aSend * kInverse
  aDirect = aSignal * kInverse
  if giLocalReverb != 0 then
    aLocal = aSend * (1 - kInverse)
    aLeft, aRight reverbsc aLocal, aLocal, 0.73, 7500
    aDirect = aDirect + 0.55 * (aLeft + aRight)
  endif
  spatial_ambix_enc_mix gaField, aDirect, kAz, kEl, 3, 0, 1, 3
endin

instr 90
  iTapAz[] init 22
  iTapEl[] init 22
  iTap = 0
  while iTap < 22 do
    iTapAz[iTap] = 360 * frac(iTap * 0.381966011250105)
    iTapEl[iTap] = -60 + 30 * (iTap % 5)
    iTap += 1
  od
  iWetMatrix[][] spatial_ambix_matrix iTapAz, iTapEl, 3

  iSpeakerAz[] fillarray 30, 330
  iSpeakerEl[] fillarray 0, 0
  iSpeakerGains[][] spatial_ambix_matrix iSpeakerAz, iSpeakerEl, 3
  iStereo[][] init 2, 16
  iChannel = 0
  while iChannel < 16 do
    iScale = 0.28 / (1 + int(sqrt(iChannel)))
    iStereo[0][iChannel] = iScale * iSpeakerGains[iChannel][0]
    iStereo[1][iChannel] = iScale * iSpeakerGains[iChannel][1]
    iTap = 0
    while iTap < 22 do
      iWetMatrix[iChannel][iTap] = iWetMatrix[iChannel][iTap] * (0.26 / sqrt(22))
      iTap += 1
    od
    iChannel += 1
  od

  aWet[] spatial_global_reverb gaSend[0], 0.72, 1, 6300
  spatial_matrix_mix gaField, aWet, iWetMatrix
  aStereo[] init 2
  spatial_matrix_mix aStereo, gaField, iStereo
  spatial_dcblock2 aStereo, 2
  out aStereo
  clear aStereo
  clear gaField
  clear gaSend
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
