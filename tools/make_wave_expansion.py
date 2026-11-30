#!/usr/bin/env python3
"""Generate sixteen original, band-limited 64 x 256 WaveEdit tables."""

import argparse
import hashlib
import json
from pathlib import Path
import wave

import numpy as np


FRAMES, FRAME_SIZE, RATE = 64, 256, 44100
PHASE = 2 * np.pi * np.arange(FRAME_SIZE) / FRAME_SIZE
HARMONIC = np.arange(1, 21)
PHASE_GRID = HARMONIC[:, None] * PHASE
ROLL_OFF = np.cos(np.pi * np.maximum(HARMONIC - 12, 0) / 18) ** 2


def partials(amplitude, phase=0):
    return (np.asarray(amplitude)[:, None] * np.sin(PHASE_GRID + np.asarray(phase).reshape(-1, 1))).sum(axis=0)


def gaussian(center, width):
    return np.exp(-0.5 * ((HARMONIC - center) / width) ** 2)


def sub_lantern(t):
    return np.sin(PHASE) + t**1.4 * (0.46*np.sin(2*PHASE) + 0.28*np.sin(3*PHASE) + 0.13*np.sin(5*PHASE))


def copper_pulse(t):
    width = 0.5 - 0.34*t
    return partials(np.sin(np.pi*HARMONIC*width) / HARMONIC, np.pi/2)


def velvet_saw(t):
    return partials(np.exp(-(HARMONIC-1)*(0.72-0.69*t)) / HARMONIC**0.85)


def split_reed(t):
    reed = partials(((HARMONIC & 1) / HARMONIC**1.3) * (1 + 2*t*gaussian(5, 2.0)))
    return reed + t * (0.34*np.sin(2*PHASE) - 0.18*np.sin(4*PHASE))


def amber_vowels(t):
    first = np.interp(t, [0, 0.5, 1], [2, 4.2, 2.8])
    second = np.interp(t, [0, 0.5, 1], [5.2, 8.5, 13])
    envelope = np.exp(-0.19*(HARMONIC-1)) + 2.2*gaussian(first, 0.95) + 1.4*gaussian(second, 1.4)
    return partials(envelope / HARMONIC**0.64, 0.11 * HARMONIC**1.4)


def silver_choir(t):
    blend = 0.5 - 0.5*np.cos(2*np.pi*t)
    voices = 0.68*gaussian(3.8+2*t, 1.5) + 0.62*blend*gaussian(8.6+3*t, 1.8)
    envelope = voices / HARMONIC**0.48 + 0.57*np.exp(-0.26*(HARMONIC-1))
    return partials(envelope, -0.16*HARMONIC + 0.45*t*np.sin(HARMONIC*0.8))


def glass_airways(t):
    odd = (HARMONIC & 1) * (0.46 + 1.6*gaussian(7.0, 2.8)*t) / HARMONIC**1.1
    air = partials(odd, (HARMONIC % 4 == 3) * np.pi)
    return air + 0.24*t*np.sin(2*PHASE+0.7) + 0.08*t*np.sin(10*PHASE)


def organ_fold(t):
    low = 0.79*np.sin(PHASE) + (0.28+0.48*t)*np.sin(2*PHASE) + 0.3*t*np.sin(3*PHASE)
    high = (0.40*t)*np.sin(4*PHASE) - (0.48*t*t)*np.sin(6*PHASE) + 0.28*t*np.sin(8*PHASE)
    return np.tanh((1 + 1.8*t)*(low + high))


def tin_halo(t):
    metallic = np.sin(PHASE + (0.15+2.55*t)*np.sin(5*PHASE))
    return 0.44*np.sin(PHASE) + 0.85*metallic + 0.13*t*np.sin(9*PHASE)


def rosin_arc(t):
    tilt = np.exp(-(0.52-0.39*t)*(HARMONIC-1)) / HARMONIC**0.72
    comb = 0.64 + 0.55*np.sin(HARMONIC*(0.43+1.10*t))**2
    return partials(tilt*comb, 0.24*HARMONIC*(HARMONIC-1) - 0.27*t*HARMONIC)


def quartz_bells(t):
    peaks = 0.48*gaussian(6.2+1.9*t, 0.67) + 0.46*gaussian(11.0+4.0*t, 0.82)
    base = 0.70*(HARMONIC==1) + 0.24*(HARMONIC==2) + 0.16*(HARMONIC==3)
    return partials(base+peaks, np.pi*np.sin(HARMONIC*0.57))


def ringing_dust(t):
    comb = 0.19*gaussian(5.1+4.7*t, 2.2) + 0.15*t*gaussian(15, 3.1)
    comb *= 0.78 + 0.22*np.cos(HARMONIC*2.53)
    anchors = 0.52*(HARMONIC==1) + 0.33*(HARMONIC==3)
    return partials(anchors+comb, (HARMONIC*HARMONIC*0.873 + t*HARMONIC*0.4) % (2*np.pi))


def binary_steps(t):
    base = 0.81*np.sin(PHASE) + 0.19*np.sin(2*PHASE)
    steps = np.floor(2.2 * base + 0.5) / 2.2
    clock = np.sign(np.sin(3*PHASE+0.4))
    return (1-t)*base + (t-0.28*t*t)*steps + 0.28*t*t*clock


def phase_ladder(t):
    warp = PHASE + (0.1+2.0*t)*np.sin(2*PHASE) + 0.9*t*np.sin(4*PHASE+0.4)
    return (1-0.2*t)*np.sin(warp) + 0.18*np.sin(2*PHASE+0.26) + 0.24*t*t*np.sin(6*PHASE)


def hollow_spiral(t):
    odd = (HARMONIC & 1) * 0.65 / HARMONIC**1.08
    top = 0.56*gaussian(3.3+10*t, 1.95) / HARMONIC**0.43
    return partials(odd+top, HARMONIC*0.17 + 4.4*t*np.cos(0.56*HARMONIC))


def folding_light(t):
    drive = 0.85 + 3.3*t
    folded = 2/np.pi*np.arcsin(np.sin(drive*(np.sin(PHASE)+0.23*t*np.sin(2*PHASE))))
    return 0.48*folded + 0.34*np.sin(PHASE) + 0.12*t*np.sin(3*PHASE)


BANKS = (
    ("Sub Lantern", "Bass and pulse", "Round sub opens into a warm octave and fifth.", sub_lantern),
    ("Copper Pulse", "Bass and pulse", "Centered square narrows into a pinched pulse.", copper_pulse),
    ("Velvet Saw", "Bass and pulse", "Soft saw opens into a full bright stack of partials.", velvet_saw),
    ("Split Reed", "Bass and pulse", "A hollow bass grows an octave edge and nasal fifth.", split_reed),
    ("Amber Vowels", "Voices and organs", "A focused vowel moves from oo through ah to eh.", amber_vowels),
    ("Silver Choir", "Voices and organs", "A soft choir-like tone brightens in the center of the table.", silver_choir),
    ("Glass Airways", "Voices and organs", "A dark odd-harmonic reed takes on a glassy tail.", glass_airways),
    ("Organ Fold", "Voices and organs", "Drawbar intervals swell into rounded saturation.", organ_fold),
    ("Tin Halo", "Metal and strings", "A clean center tone gains metallic sidebands.", tin_halo),
    ("Rosin Arc", "Metal and strings", "A moving comb opens a dark bowed color.", rosin_arc),
    ("Quartz Bells", "Metal and strings", "Two high clusters sweep above a steady tuned bell core.", quartz_bells),
    ("Ringing Dust", "Metal and strings", "Dry tuned texture grows brighter grit as Position advances.", ringing_dust),
    ("Binary Steps", "Digital and motion", "A rounded waveform moves toward stepped digital edges.", binary_steps),
    ("Phase Ladder", "Digital and motion", "Even phase modulation reshapes the tone through three lobes.", phase_ladder),
    ("Hollow Spiral", "Digital and motion", "A harmonic cluster sweeps upward while the phases rotate.", hollow_spiral),
    ("Folding Light", "Digital and motion", "Rising drive folds a rounded tone into a luminous buzz.", folding_light),
)


def encode(formula):
    frames = []
    for position in np.linspace(0, 1, FRAMES):
        spectrum = np.fft.rfft(formula(position))
        spectrum[0] = 0
        spectrum[1:21] *= ROLL_OFF
        spectrum[21:] = 0
        frame = np.fft.irfft(spectrum, n=FRAME_SIZE)
        frames.append(frame * (0.34 / np.sqrt(np.mean(frame**2))))
    audio = np.asarray(frames)
    audio *= min(1, 0.84 / np.max(np.abs(audio)))
    return np.rint(audio * 32767).astype('<i2')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    report = []
    for name, family, sound, formula in BANKS:
        data = encode(formula)
        f = args.out / f'{name}.wav'
        with wave.open(str(f), 'wb') as output:
            output.setparams((1, 2, RATE, FRAMES*FRAME_SIZE, 'NONE', 'not compressed'))
            output.writeframes(data.tobytes())
        scaled = data.astype(float) / 32768
        dc = float(np.max(np.abs(np.mean(scaled, axis=1))))
        peak = float(np.max(np.abs(scaled)))
        rms = float(np.sqrt(np.mean(scaled**2)))
        step = float(np.max(np.sqrt(np.mean(np.diff(scaled, axis=0)**2, axis=1))))
        travel = float(np.max(np.sqrt(np.mean((scaled-scaled[0])**2, axis=1))))
        assert dc < 0.00004 and peak < 0.85 and step < 0.16 and travel > 0.10, name
        report.append({'name': name, 'family': family, 'sound': sound, 'file': f.name,
                       'frames': FRAMES, 'samples_per_frame': FRAME_SIZE, 'wav_rate': RATE,
                       'peak': round(peak, 6), 'rms': round(rms, 6),
                       'max_adjacent_frame_change': round(step, 6), 'max_morph_change': round(travel, 6),
                       'sha256': hashlib.sha256(f.read_bytes()).hexdigest()})
    (args.out/'wave-library.json').write_text(json.dumps(report, indent=2)+'\n')
    for bank in report:
        print(f"{bank['name']}: peak {bank['peak']:.3f}, adjacent frames {bank['max_adjacent_frame_change']:.3f}, morph {bank['max_morph_change']:.3f}")


if __name__=='__main__':
    main()
