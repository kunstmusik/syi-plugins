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

; 0: direct values, 1: named channels, 2: scheduled named channels, 3: scheduled arrays.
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
; 0 chooses up to one bus group per Csound thread in direct and scheduled modes.
#ifndef DENSE_BUS_GROUPS
#define DENSE_BUS_GROUPS #0#
#end

giControl = $DENSE_CONTROL
giDoppler = $DENSE_DOPPLER
giLocalReverb = $DENSE_LOCAL_REVERB
giRequestedGroups = $DENSE_BUS_GROUPS
giThreads = spatial_thread_count()
giAutoGroups = (giControl == 0 || giControl == 2 || giControl == 3 ? min(giThreads, 4) : 1)
giGroups = (giRequestedGroups == 0 ? giAutoGroups : giRequestedGroups)
giSine = ftgen(0, 0, 8192, 10, 1)
gaField[] = init(16)
gaSend[] = init(1)
gaField2[] = init(16)
gaSend2[] = init(1)
gaField3[] = init(16)
gaSend3[] = init(1)
gaField4[] = init(16)
gaSend4[] = init(1)

giGrainsPerWave = 25
; Three 0.25-second waves leave a full wave between a 0.5-second note's end
; and reuse of its slot, including at partial k-block boundaries.
giArraySlots = ceil(3 * giGrainsPerWave / max(1, giGroups))
#define DENSE_ARRAY_BANK(Group'Audio'Control) #
  $Audio[] = init(3 * (giControl == 3 && giGroups >= $Group ? giArraySlots : 1))
  $Control[] = init(6 * (giControl == 3 && giGroups >= $Group ? giArraySlots : 1))
#
$DENSE_ARRAY_BANK(1'gaGrainAudio'gkGrainControl)
$DENSE_ARRAY_BANK(2'gaGrainAudio2'gkGrainControl2)
$DENSE_ARRAY_BANK(3'gaGrainAudio3'gkGrainControl3)
$DENSE_ARRAY_BANK(4'gaGrainAudio4'gkGrainControl4)

opcode DenseSignal(iId:i, iLength:i):(a,a,a,k,k,k,k,k,k)
  iPhase = frac(iId * 0.618033988749895)
  iDegree = iId % 5
  iSemitone = (iDegree == 0 ? 0 : iDegree == 1 ? 2 : iDegree == 2 ? 4 : iDegree == 3 ? 7 : 9)
  iPitch = cpsmidinn(43 + iSemitone + 12 * (int(iId / 5) % 4))
  kTravel = line:k(0, iLength, 1)
  kAngle = 2 * $M_PI * (iPhase + (0.18 + 0.19 * frac(iPhase * 7)) * kTravel)
  kRadius = 3.05 + 0.95 * sin(kAngle * 1.7 + iPhase)
  kX = kRadius * cos(kAngle)
  kY = kRadius * sin(kAngle)
  kZ = 1.1 * sin(kAngle * 1.25)
  kPitch = iPitch * (0.975 + 0.075 * kTravel)
  kGain = 0.82 + 0.18 * sin(kAngle * 2)
  kTone = 0.48 + 0.26 * sin(kAngle * 3)
  kSpace = 0.20 + 0.08 * cos(kAngle)
  aBody = oscili:a(0.095, kPitch, giSine, iPhase)
  aAir = oscili:a(0.038, kPitch * (2.11 + 0.35 * iPhase), giSine, frac(iPhase * 2))
  aWindow = linseg:a(0, iLength * 0.11, 1, iLength * 0.18, 0.64, iLength * 0.55, 0, iLength * 0.16, 0)
  xout(aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace)
endop

#define DENSE_CHANNEL_NAMES #
  SBody = sprintf("dense.%d.body", iId)
  SAir = sprintf("dense.%d.air", iId)
  SWindow = sprintf("dense.%d.window", iId)
  SX = sprintf("dense.%d.x", iId)
  SY = sprintf("dense.%d.y", iId)
  SZ = sprintf("dense.%d.z", iId)
  SGain = sprintf("dense.%d.gain", iId)
  STone = sprintf("dense.%d.tone", iId)
  SSpace = sprintf("dense.%d.space", iId)
#

#define DENSE_WRITE_CHANNELS #
  chnset(aBody, SBody)
  chnset(aAir, SAir)
  chnset(aWindow, SWindow)
  chnset(kX, SX)
  chnset(kY, SY)
  chnset(kZ, SZ)
  chnset(kGain, SGain)
  chnset(kTone, STone)
  chnset(kSpace, SSpace)
#

instr 1
  if giRequestedGroups < 0 || giRequestedGroups > 4 || giRequestedGroups != floor(giRequestedGroups) then
    prints("DENSE_BUS_GROUPS must be an integer from 0 to 4\n")
    exitnow(-1)
  endif
  prints("Dense bus groups: %d (Csound threads: %d)\n", giGroups, giThreads)
  iFirstVoice = (giControl == 0 ? 20 : (giControl == 2 ? 40 : (giControl == 3 ? 50 : 30)))
  ; Two waves overlap for most of the score. Offsets cross ksmps boundaries.
  iWave = 0
  while iWave < p4 do
    iGrain = 0
    while iGrain < giGrainsPerWave do
      iId = giGrainsPerWave * iWave + iGrain
      iGroup = iId % giGroups
      iStart = (43 + 12000 * iWave + 13 * iGrain) / sr
      if giControl == 2 then
        schedule(10, iStart, 0.5, iId)
      elseif giControl == 3 then
        schedule(11 + iGroup, iStart, 0.5, iId)
      endif
      schedule(iFirstVoice + iGroup, iStart, 0.5, iId)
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

#define DENSE_ARRAY_SLOT #
  iSlot = int(iId / giGroups) % giArraySlots
  iAudioBase = 3 * iSlot
  iControlBase = 6 * iSlot
#

; Producer/worker pairs share just their own group's arrays in Csound's
; dependency graph. Lower-numbered producers publish before worker reads.
#define DENSE_ARRAY_PRODUCER(Number'Audio'Control) #
instr $Number
  iId = p4
  $DENSE_ARRAY_SLOT
  aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace = DenseSignal(iId, p3)
  $Audio[iAudioBase] = aBody
  $Audio[iAudioBase + 1] = aAir
  $Audio[iAudioBase + 2] = aWindow
  $Control[iControlBase] = kX
  $Control[iControlBase + 1] = kY
  $Control[iControlBase + 2] = kZ
  $Control[iControlBase + 3] = kGain
  $Control[iControlBase + 4] = kTone
  $Control[iControlBase + 5] = kSpace
endin
#
$DENSE_ARRAY_PRODUCER(11'gaGrainAudio'gkGrainControl)
$DENSE_ARRAY_PRODUCER(12'gaGrainAudio2'gkGrainControl2)
$DENSE_ARRAY_PRODUCER(13'gaGrainAudio3'gkGrainControl3)
$DENSE_ARRAY_PRODUCER(14'gaGrainAudio4'gkGrainControl4)

#define DENSE_DIRECT_INPUT #
  aBody, aAir, aWindow, kX, kY, kZ, kGain, kTone, kSpace = DenseSignal(iId, p3)
#

#define DENSE_READ_CHANNELS #
  aBody = chnget:a(SBody)
  aAir = chnget:a(SAir)
  aWindow = chnget:a(SWindow)
  kX = chnget:k(SX)
  kY = chnget:k(SY)
  kZ = chnget:k(SZ)
  kGain = chnget:k(SGain)
  kTone = chnget:k(STone)
  kSpace = chnget:k(SSpace)
#

#define DENSE_NAMED_INPUT #
  $DENSE_DIRECT_INPUT
  $DENSE_CHANNEL_NAMES
  if giControl == 1 then
    $DENSE_WRITE_CHANNELS
  endif
  $DENSE_READ_CHANNELS
#

; Scheduled workers only read channels, so Csound can run them concurrently
; on separate buses after the producers.
#define DENSE_SCHEDULED_INPUT #
  $DENSE_CHANNEL_NAMES
  $DENSE_READ_CHANNELS
#

#define DENSE_ARRAY_INPUT(Audio'Control) #
  $DENSE_ARRAY_SLOT
  aBody = $Audio[iAudioBase]
  aAir = $Audio[iAudioBase + 1]
  aWindow = $Audio[iAudioBase + 2]
  kX = $Control[iControlBase]
  kY = $Control[iControlBase + 1]
  kZ = $Control[iControlBase + 2]
  kGain = $Control[iControlBase + 3]
  kTone = $Control[iControlBase + 4]
  kSpace = $Control[iControlBase + 5]
#

; Each worker has fixed bus names.
#define DENSE_VOICE(Number'Field'Send'Input) #
instr $Number
  iId = p4
  $Input

  aSignal = (aBody + aAir * kTone) * aWindow * kGain
  kAz, kEl, kDistance = spatial_xyz2aed(kX, kY, kZ)
  if giDoppler == 1 then
    aSignal = spatial_doppler(aSignal, kDistance * 1.75, 0, 345, 6, 0.04)
  elseif giDoppler == 2 then
    aDelay = interp(kDistance * (1.75 / 345), 0, 1)
    aSignal = spatial_vdelayxw(aSignal, aDelay, 0.04, 1024)
  endif
  kInverse = 1 / max(1, kDistance)
  aSignal = spatial_distance_filter(aSignal, 22000 * sqrt(kInverse))
  spatial_early_ref_mix($Field, aSignal, kAz, kEl, kDistance, 8, 7, 4, 0.20, 7200, 0, 1.75, 3, 2, 0, 5)

  aSend = delay(aSignal * sqrt(kInverse) * kSpace, 0.012 + (iId % 7) * 0.001)
  spatial_bus_mix($Send, aSend * kInverse)
  aDirect = aSignal * kInverse
  if giLocalReverb != 0 then
    aLocal = aSend * (1 - kInverse)
    aLeft, aRight = reverbsc(aLocal, aLocal, 0.73, 7500)
    aDirect = aDirect + 0.55 * (aLeft + aRight)
  endif
  spatial_ambix_enc_mix($Field, aDirect, kAz, kEl, 3, 0, 1, 3)
endin
#

$DENSE_VOICE(20'gaField'gaSend'$DENSE_DIRECT_INPUT)
$DENSE_VOICE(21'gaField2'gaSend2'$DENSE_DIRECT_INPUT)
$DENSE_VOICE(22'gaField3'gaSend3'$DENSE_DIRECT_INPUT)
$DENSE_VOICE(23'gaField4'gaSend4'$DENSE_DIRECT_INPUT)
$DENSE_VOICE(30'gaField'gaSend'$DENSE_NAMED_INPUT)
$DENSE_VOICE(31'gaField2'gaSend2'$DENSE_NAMED_INPUT)
$DENSE_VOICE(32'gaField3'gaSend3'$DENSE_NAMED_INPUT)
$DENSE_VOICE(33'gaField4'gaSend4'$DENSE_NAMED_INPUT)
$DENSE_VOICE(40'gaField'gaSend'$DENSE_SCHEDULED_INPUT)
$DENSE_VOICE(41'gaField2'gaSend2'$DENSE_SCHEDULED_INPUT)
$DENSE_VOICE(42'gaField3'gaSend3'$DENSE_SCHEDULED_INPUT)
$DENSE_VOICE(43'gaField4'gaSend4'$DENSE_SCHEDULED_INPUT)
$DENSE_VOICE(50'gaField'gaSend'$DENSE_ARRAY_INPUT(gaGrainAudio'gkGrainControl))
$DENSE_VOICE(51'gaField2'gaSend2'$DENSE_ARRAY_INPUT(gaGrainAudio2'gkGrainControl2))
$DENSE_VOICE(52'gaField3'gaSend3'$DENSE_ARRAY_INPUT(gaGrainAudio3'gkGrainControl3))
$DENSE_VOICE(53'gaField4'gaSend4'$DENSE_ARRAY_INPUT(gaGrainAudio4'gkGrainControl4))

#define DENSE_MERGE(Field'Send) #
  spatial_bus_mix(gaField, $Field)
  spatial_bus_mix(gaSend, $Send)
  clear($Field)
  clear($Send)
#

instr 90
  iTapAz[] = init(22)
  iTapEl[] = init(22)
  iTap = 0
  while iTap < 22 do
    iTapAz[iTap] = 360 * frac(iTap * 0.381966011250105)
    iTapEl[iTap] = -60 + 30 * (iTap % 5)
    iTap += 1
  od
  iWetMatrix[][] = spatial_ambix_matrix(iTapAz, iTapEl, 3)

  iSpeakerAz[] = fillarray(30, 330)
  iSpeakerEl[] = fillarray(0, 0)
  iSpeakerGains[][] = spatial_ambix_matrix(iSpeakerAz, iSpeakerEl, 3)
  iStereo[][] = init(2, 16)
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

  if giGroups >= 2 then
    $DENSE_MERGE(gaField2'gaSend2)
  endif
  if giGroups >= 3 then
    $DENSE_MERGE(gaField3'gaSend3)
  endif
  if giGroups >= 4 then
    $DENSE_MERGE(gaField4'gaSend4)
  endif
  aWet[] = spatial_global_reverb(gaSend[0], 0.72, 1, 6300)
  spatial_matrix_mix(gaField, aWet, iWetMatrix)
  aStereo[] = init(2)
  spatial_matrix_mix(aStereo, gaField, iStereo)
  spatial_dcblock2(aStereo, 2)
  out(aStereo)
  clear(aStereo)
  clear(gaField)
  clear(gaSend)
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
