<CsoundSynthesizer>
<CsOptions>
; -d: suppress displays, -n: no audio output (for offline), -m0: minimal messages
-d -n -m0
</CsOptions>

<CsInstruments>
; ============================================================================
; FM Beats - Electronic music composition for MGFX visualization
; ============================================================================
;
; Control channels exported to JavaScript:
;   envelope  - Overall amplitude envelope (0-1)
;   frequency - Current bass frequency in Hz
;   beat      - Beat trigger (1 on kick/snare, 0 otherwise)
;   hihat     - Hi-hat level (0-1)
;   bass      - Bass level (0-1)
;
; Audio: 48kHz stereo, ksmps=50 (clean division for 120fps video)
; ============================================================================

sr = 48000
ksmps = 50
nchnls = 2
0dbfs = 1

; Global control channels
gkEnvelope init 0
gkFrequency init 55
gkBeatTrigger init 0
gkHiHat init 0
gkBassLevel init 0

; Global reverb send
gaRevL init 0
gaRevR init 0

; ============================================================================
; Instruments
; ============================================================================

; --- FM Bass Synth ---
instr FMBass
    ifreq = p4
    iamp = p5

    ; Amplitude envelope with punch
    kenv linseg 0, 0.005, 1, 0.02, 0.7, p3 - 0.175, 0.6, 0.15, 0

    ; FM synthesis - carrier + 2 modulators
    kmod1 = ifreq * 2
    kmod2 = ifreq * 3
    kindx1 = 4 * kenv   ; Modulation index follows envelope
    kindx2 = 2 * kenv

    amod1 oscili kindx1 * kmod1, kmod1
    amod2 oscili kindx2 * kmod2, kmod2
    acar oscili kenv * iamp, ifreq + amod1 + amod2

    ; Soft saturation
    aout = tanh(acar * 1.5)

    ; Sub oscillator for weight
    asub oscili kenv * iamp * 0.3, ifreq * 0.5

    ; Mix
    aout = aout + asub

    ; Stereo with subtle movement
    kpan = 0.5 + sin(lfo:k(0.2, 0.5)) * 0.1
    al, ar pan2 aout * 0.7, kpan

    outs al, ar

    ; Reverb send
    gaRevL += al * 0.15
    gaRevR += ar * 0.15

    ; Export visualization data
    gkBassLevel = kenv
    gkEnvelope = max(gkEnvelope, kenv)
    gkFrequency = ifreq
    chnset gkEnvelope, "envelope"
    chnset gkFrequency, "frequency"
    chnset gkBassLevel, "bass"
endin

; --- Kick Drum ---
instr Kick
    iamp = p4

    ; Pitch envelope: fast drop
    kpitch expon 300, 0.07, 40

    ; Amplitude envelope
    kenv expon iamp, p3, 0.001

    ; Sine oscillator
    aosc oscili kenv, kpitch

    ; Click transient
    aclick noise kenv * 0.3, 0
    aclick butterlp aclick, 8000
    aclick = aclick * expon:a(1, 0.01, 0.001)

    ; Mix and soft clip
    aout = tanh((aosc + aclick) * 1.8) * 0.9

    outs aout, aout

    ; Beat trigger
    gkBeatTrigger = 1
    gkEnvelope = max(gkEnvelope, kenv)
    chnset 1, "beat"
    chnset gkEnvelope, "envelope"
endin

; --- Snare Drum ---
instr Snare
    iamp = p4

    ; Body (pitched component)
    kpitch expon 280, 0.05, 120
    kbody expon iamp * 0.7, 0.15, 0.001
    abody oscili kbody, kpitch

    ; Noise component
    knoiz expon iamp, 0.2, 0.001
    anoiz noise knoiz, 0
    anoiz butterbp anoiz, 3000, 2000

    ; Mix
    aout = (abody + anoiz * 0.5) * 0.8

    ; Stereo spread
    al = aout * 0.6
    ar = aout * 0.6

    outs al, ar

    ; Reverb send
    gaRevL += al * 0.25
    gaRevR += ar * 0.25

    ; Beat trigger
    gkBeatTrigger = 1
    gkEnvelope = max(gkEnvelope, kbody + knoiz)
    chnset 1, "beat"
    chnset gkEnvelope, "envelope"
endin

; --- Hi-Hat ---
instr HiHat
    iamp = p4
    iopen = p5  ; 0 = closed, 1 = open

    ; Noise source
    anoise noise iamp, 0

    ; Envelope (shorter for closed)
    if iopen == 0 then
        kenv expon 1, 0.05, 0.001
    else
        kenv expon 1, 0.25, 0.001
    endif

    ; Bandpass for metallic tone
    aout butterbp anoise, 8000, 4000
    aout = aout * kenv

    ; High shelf for brightness
    aout pareq aout, 10000, 3, 1

    ; Soft clip
    aout = tanh(aout * 2) * 0.5

    ; Stereo spread
    kpan = 0.35 + iopen * 0.3
    al, ar pan2 aout, kpan

    outs al, ar

    ; Export
    gkHiHat = kenv
    chnset gkHiHat, "hihat"
endin

; --- Pad Synth ---
instr Pad
    ifreq = p4
    iamp = p5

    ; Slow envelope
    kenv linseg 0, 0.5, iamp, p3 - 1.5, iamp, 1, 0

    ; Detuned oscillators with slow LFO
    klfo lfo 0.003, 0.3
    a1 oscili kenv * 0.4, ifreq * (1 + klfo)
    a2 oscili kenv * 0.4, ifreq * (1 - klfo)
    a3 oscili kenv * 0.25, ifreq * 0.5
    a4 oscili kenv * 0.15, ifreq * 2.01

    aout = a1 + a2 + a3 + a4

    ; Low-pass filter with slight movement
    kcutoff = 1500 + kenv * 500
    aout butterlp aout, kcutoff

    ; Stereo spread
    al, ar pan2 aout * 0.5, 0.5

    outs al, ar

    ; Heavy reverb send for pads
    gaRevL += al * 0.4
    gaRevR += ar * 0.4
endin

; --- Lead Synth ---
instr Lead
    ifreq = p4
    iamp = p5

    ; Envelope with attack
    kenv linseg 0, 0.02, iamp, 0.1, iamp * 0.7, p3 - 0.22, iamp * 0.6, 0.1, 0

    ; PWM oscillator
    kpw = 0.3 + lfo:k(0.2, 2)
    aosc vco2 kenv, ifreq, 2, kpw

    ; Filter with envelope
    kcutoff = 500 + kenv * 3000
    aout moogladder aosc, kcutoff, 0.3

    ; Chorus effect
    adel vdelay aout, 20 + lfo:a(10, 0.7), 50
    aout = (aout + adel * 0.5) * 0.7

    ; Stereo
    al, ar pan2 aout, 0.5

    outs al, ar

    ; Reverb
    gaRevL += al * 0.3
    gaRevR += ar * 0.3

    ; Export
    gkEnvelope = max(gkEnvelope, kenv)
    chnset gkEnvelope, "envelope"
endin

; --- Reverb Effect ---
instr Reverb
    ; Simple stereo reverb
    arevL, arevR reverbsc gaRevL, gaRevR, 0.85, 10000

    outs arevL * 0.5, arevR * 0.5

    ; Clear send buses
    gaRevL = 0
    gaRevR = 0
endin

; --- Control Signal Reset ---
; Resets triggers after a brief moment
instr Reset
    gkBeatTrigger = 0
    gkEnvelope = gkEnvelope * 0.95  ; Decay
    chnset 0, "beat"
    chnset gkEnvelope, "envelope"
endin

</CsInstruments>

<CsScore>
; ============================================================================
; Score: 30 seconds at 120 BPM
; Beat = 0.5 seconds, Bar = 2 seconds
; ============================================================================

t 0 120  ; 120 BPM

; Reverb runs throughout
i "Reverb" 0 31

; Reset signal runs frequently
#define RESET(start'end) #
i "Reset" $start. + 0.05 0.01
#

; --- Intro: Kick only (0-4s) ---
i "Kick" 0 0.2 0.9
$RESET(0'0.05)
i "Kick" 0.5 0.2 0.7
$RESET(0.5'0.55)
i "Kick" 1 0.2 0.9
$RESET(1'1.05)
i "Kick" 1.5 0.2 0.7
$RESET(1.5'1.55)
i "Kick" 2 0.2 0.9
$RESET(2'2.05)
i "Kick" 2.5 0.2 0.7
$RESET(2.5'2.55)
i "Kick" 3 0.2 0.9
$RESET(3'3.05)
i "Kick" 3.5 0.2 0.7
$RESET(3.5'3.55)

; --- Section A: Full drums + bass (4-12s) ---
; Kick pattern
i "Kick" 4 0.2 0.9
$RESET(4'4.05)
i "Kick" 5 0.2 0.9
$RESET(5'5.05)
i "Kick" 6 0.2 0.9
$RESET(6'6.05)
i "Kick" 7 0.2 0.9
$RESET(7'7.05)
i "Kick" 8 0.2 0.9
$RESET(8'8.05)
i "Kick" 9 0.2 0.9
$RESET(9'9.05)
i "Kick" 10 0.2 0.9
$RESET(10'10.05)
i "Kick" 11 0.2 0.9
$RESET(11'11.05)

; Snares on 2 and 4
i "Snare" 5 0.2 0.7
$RESET(5'5.05)
i "Snare" 7 0.2 0.7
$RESET(7'7.05)
i "Snare" 9 0.2 0.7
$RESET(9'9.05)
i "Snare" 11 0.2 0.7
$RESET(11'11.05)

; Hi-hats (8th notes)
i "HiHat" 4    0.1 0.4 0
i "HiHat" 4.25 0.1 0.3 0
i "HiHat" 4.5  0.1 0.4 0
i "HiHat" 4.75 0.1 0.3 0
i "HiHat" 5    0.1 0.4 0
i "HiHat" 5.25 0.1 0.3 0
i "HiHat" 5.5  0.1 0.4 1  ; Open on upbeat
i "HiHat" 5.75 0.1 0.3 0
i "HiHat" 6    0.1 0.4 0
i "HiHat" 6.25 0.1 0.3 0
i "HiHat" 6.5  0.1 0.4 0
i "HiHat" 6.75 0.1 0.3 0
i "HiHat" 7    0.1 0.4 0
i "HiHat" 7.25 0.1 0.3 0
i "HiHat" 7.5  0.1 0.4 1
i "HiHat" 7.75 0.1 0.3 0
i "HiHat" 8    0.1 0.4 0
i "HiHat" 8.25 0.1 0.3 0
i "HiHat" 8.5  0.1 0.4 0
i "HiHat" 8.75 0.1 0.3 0
i "HiHat" 9    0.1 0.4 0
i "HiHat" 9.25 0.1 0.3 0
i "HiHat" 9.5  0.1 0.4 1
i "HiHat" 9.75 0.1 0.3 0
i "HiHat" 10    0.1 0.4 0
i "HiHat" 10.25 0.1 0.3 0
i "HiHat" 10.5  0.1 0.4 0
i "HiHat" 10.75 0.1 0.3 0
i "HiHat" 11    0.1 0.4 0
i "HiHat" 11.25 0.1 0.3 0
i "HiHat" 11.5  0.1 0.4 1
i "HiHat" 11.75 0.1 0.3 0

; Bass pattern (E minor)
i "FMBass" 4   0.4 55.0 0.9    ; E1
i "FMBass" 4.5 0.4 55.0 0.7
i "FMBass" 5   0.3 73.4 0.8    ; D2
i "FMBass" 5.5 0.4 55.0 0.7
i "FMBass" 6   0.4 55.0 0.9
i "FMBass" 6.5 0.3 82.4 0.8    ; E2
i "FMBass" 7   0.4 55.0 0.8
i "FMBass" 7.5 0.4 73.4 0.7

i "FMBass" 8   0.4 55.0 0.9
i "FMBass" 8.5 0.4 55.0 0.7
i "FMBass" 9   0.3 73.4 0.8
i "FMBass" 9.5 0.4 55.0 0.7
i "FMBass" 10  0.4 55.0 0.9
i "FMBass" 10.5 0.3 82.4 0.8
i "FMBass" 11  0.4 55.0 0.8
i "FMBass" 11.5 0.4 73.4 0.7

; --- Section B: Add pads (12-20s) ---
; Drums continue
i "Kick" 12 0.2 0.9
$RESET(12'12.05)
i "Kick" 13 0.2 0.9
$RESET(13'13.05)
i "Kick" 14 0.2 0.9
$RESET(14'14.05)
i "Kick" 15 0.2 0.9
$RESET(15'15.05)
i "Kick" 16 0.2 0.9
$RESET(16'16.05)
i "Kick" 17 0.2 0.9
$RESET(17'17.05)
i "Kick" 18 0.2 0.9
$RESET(18'18.05)
i "Kick" 19 0.2 0.9
$RESET(19'19.05)

i "Snare" 13 0.2 0.7
$RESET(13'13.05)
i "Snare" 15 0.2 0.7
$RESET(15'15.05)
i "Snare" 17 0.2 0.7
$RESET(17'17.05)
i "Snare" 19 0.2 0.7
$RESET(19'19.05)

; More hi-hats
i "HiHat" 12    0.1 0.4 0
i "HiHat" 12.25 0.1 0.3 0
i "HiHat" 12.5  0.1 0.4 0
i "HiHat" 12.75 0.1 0.3 0
i "HiHat" 13    0.1 0.4 0
i "HiHat" 13.25 0.1 0.3 0
i "HiHat" 13.5  0.1 0.4 1
i "HiHat" 13.75 0.1 0.3 0
i "HiHat" 14    0.1 0.4 0
i "HiHat" 14.25 0.1 0.3 0
i "HiHat" 14.5  0.1 0.4 0
i "HiHat" 14.75 0.1 0.3 0
i "HiHat" 15    0.1 0.4 0
i "HiHat" 15.25 0.1 0.3 0
i "HiHat" 15.5  0.1 0.4 1
i "HiHat" 15.75 0.1 0.3 0
i "HiHat" 16    0.1 0.4 0
i "HiHat" 16.25 0.1 0.3 0
i "HiHat" 16.5  0.1 0.4 0
i "HiHat" 16.75 0.1 0.3 0
i "HiHat" 17    0.1 0.4 0
i "HiHat" 17.25 0.1 0.3 0
i "HiHat" 17.5  0.1 0.4 1
i "HiHat" 17.75 0.1 0.3 0
i "HiHat" 18    0.1 0.4 0
i "HiHat" 18.25 0.1 0.3 0
i "HiHat" 18.5  0.1 0.4 0
i "HiHat" 18.75 0.1 0.3 0
i "HiHat" 19    0.1 0.4 0
i "HiHat" 19.25 0.1 0.3 0
i "HiHat" 19.5  0.1 0.4 1
i "HiHat" 19.75 0.1 0.3 0

; Bass continues
i "FMBass" 12  0.4 55.0 0.9
i "FMBass" 12.5 0.4 55.0 0.7
i "FMBass" 13  0.3 73.4 0.8
i "FMBass" 13.5 0.4 55.0 0.7
i "FMBass" 14  0.4 55.0 0.9
i "FMBass" 14.5 0.3 82.4 0.8
i "FMBass" 15  0.4 55.0 0.8
i "FMBass" 15.5 0.4 73.4 0.7
i "FMBass" 16  0.4 55.0 0.9
i "FMBass" 16.5 0.4 55.0 0.7
i "FMBass" 17  0.3 73.4 0.8
i "FMBass" 17.5 0.4 55.0 0.7
i "FMBass" 18  0.4 55.0 0.9
i "FMBass" 18.5 0.3 82.4 0.8
i "FMBass" 19  0.4 55.0 0.8
i "FMBass" 19.5 0.4 73.4 0.7

; Pads enter (E minor chord: E-G-B)
i "Pad" 12 4 164.81 0.25  ; E3
i "Pad" 12 4 196.00 0.25  ; G3
i "Pad" 12 4 246.94 0.25  ; B3

; Chord change to Am (A-C-E)
i "Pad" 16 4 220.00 0.25  ; A3
i "Pad" 16 4 261.63 0.25  ; C4
i "Pad" 16 4 329.63 0.25  ; E4

; --- Section C: Lead melody (20-28s) ---
; Drums with variation
i "Kick" 20 0.2 0.9
$RESET(20'20.05)
i "Kick" 20.75 0.15 0.6  ; Offbeat kick
$RESET(20.75'20.8)
i "Kick" 21 0.2 0.9
$RESET(21'21.05)
i "Kick" 22 0.2 0.9
$RESET(22'22.05)
i "Kick" 22.75 0.15 0.6
$RESET(22.75'22.8)
i "Kick" 23 0.2 0.9
$RESET(23'23.05)
i "Kick" 24 0.2 0.9
$RESET(24'24.05)
i "Kick" 24.75 0.15 0.6
$RESET(24.75'24.8)
i "Kick" 25 0.2 0.9
$RESET(25'25.05)
i "Kick" 26 0.2 0.9
$RESET(26'26.05)
i "Kick" 26.75 0.15 0.6
$RESET(26.75'26.8)
i "Kick" 27 0.2 0.9
$RESET(27'27.05)

i "Snare" 21 0.2 0.7
$RESET(21'21.05)
i "Snare" 23 0.2 0.7
$RESET(23'23.05)
i "Snare" 25 0.2 0.7
$RESET(25'25.05)
i "Snare" 27 0.2 0.7
$RESET(27'27.05)

; Hi-hats continue
i "HiHat" 20    0.1 0.4 0
i "HiHat" 20.25 0.1 0.3 0
i "HiHat" 20.5  0.1 0.4 0
i "HiHat" 20.75 0.1 0.3 0
i "HiHat" 21    0.1 0.4 0
i "HiHat" 21.25 0.1 0.3 0
i "HiHat" 21.5  0.1 0.4 1
i "HiHat" 21.75 0.1 0.3 0
i "HiHat" 22    0.1 0.4 0
i "HiHat" 22.25 0.1 0.3 0
i "HiHat" 22.5  0.1 0.4 0
i "HiHat" 22.75 0.1 0.3 0
i "HiHat" 23    0.1 0.4 0
i "HiHat" 23.25 0.1 0.3 0
i "HiHat" 23.5  0.1 0.4 1
i "HiHat" 23.75 0.1 0.3 0
i "HiHat" 24    0.1 0.4 0
i "HiHat" 24.25 0.1 0.3 0
i "HiHat" 24.5  0.1 0.4 0
i "HiHat" 24.75 0.1 0.3 0
i "HiHat" 25    0.1 0.4 0
i "HiHat" 25.25 0.1 0.3 0
i "HiHat" 25.5  0.1 0.4 1
i "HiHat" 25.75 0.1 0.3 0
i "HiHat" 26    0.1 0.4 0
i "HiHat" 26.25 0.1 0.3 0
i "HiHat" 26.5  0.1 0.4 0
i "HiHat" 26.75 0.1 0.3 0
i "HiHat" 27    0.1 0.4 0
i "HiHat" 27.25 0.1 0.3 0
i "HiHat" 27.5  0.1 0.4 1
i "HiHat" 27.75 0.1 0.3 0

; Bass continues
i "FMBass" 20  0.4 55.0 0.9
i "FMBass" 20.5 0.4 55.0 0.7
i "FMBass" 21  0.3 73.4 0.8
i "FMBass" 21.5 0.4 55.0 0.7
i "FMBass" 22  0.4 55.0 0.9
i "FMBass" 22.5 0.3 82.4 0.8
i "FMBass" 23  0.4 55.0 0.8
i "FMBass" 23.5 0.4 73.4 0.7
i "FMBass" 24  0.4 55.0 0.9
i "FMBass" 24.5 0.4 55.0 0.7
i "FMBass" 25  0.3 73.4 0.8
i "FMBass" 25.5 0.4 55.0 0.7
i "FMBass" 26  0.4 55.0 0.9
i "FMBass" 26.5 0.3 82.4 0.8
i "FMBass" 27  0.4 55.0 0.8
i "FMBass" 27.5 0.4 73.4 0.7

; Pads continue
i "Pad" 20 4 164.81 0.25
i "Pad" 20 4 196.00 0.25
i "Pad" 20 4 246.94 0.25
i "Pad" 24 4 220.00 0.25
i "Pad" 24 4 261.63 0.25
i "Pad" 24 4 329.63 0.25

; Lead melody (E minor pentatonic)
i "Lead" 20   0.4 329.63 0.5   ; E4
i "Lead" 20.5 0.3 392.00 0.45  ; G4
i "Lead" 21   0.5 440.00 0.5   ; A4
i "Lead" 21.75 0.25 392.00 0.4 ; G4
i "Lead" 22   0.6 329.63 0.5   ; E4
i "Lead" 23   0.4 293.66 0.45  ; D4
i "Lead" 23.5 0.5 329.63 0.5   ; E4

i "Lead" 24   0.4 392.00 0.5   ; G4
i "Lead" 24.5 0.3 440.00 0.45  ; A4
i "Lead" 25   0.5 493.88 0.5   ; B4
i "Lead" 25.75 0.25 440.00 0.4 ; A4
i "Lead" 26   0.6 392.00 0.5   ; G4
i "Lead" 27   0.4 329.63 0.45  ; E4
i "Lead" 27.5 0.75 293.66 0.5  ; D4

; --- Outro (28-30s) ---
i "Kick" 28 0.2 0.8
$RESET(28'28.05)
i "Kick" 29 0.2 0.6
$RESET(29'29.05)

i "FMBass" 28 1.5 55.0 0.7
i "FMBass" 29.5 0.5 55.0 0.4

; Final pad swell
i "Pad" 28 2 164.81 0.3
i "Pad" 28 2 196.00 0.3
i "Pad" 28 2 246.94 0.3

e 30

</CsScore>
</CsoundSynthesizer>
