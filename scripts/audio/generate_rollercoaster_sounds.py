#!/usr/bin/env python3
"""
Makes the Scream Coaster ride sounds from scratch, so they are our own work with no licence to track.

Every clip is synthesised here from noise and sine waves with a fixed random seed, so running the script
again gives the same files. Import them into /Game/Minigames/Rollercoaster/Sounds/ (see the README note
at the bottom of this file); ARollercoasterCart loads them from there.

Loops are filtered in the frequency domain (shape the FFT of noise, then inverse FFT), and every tone and
wobble in a loop fits a whole number of cycles into it, so the end joins the start without a seam.

Scream Coaster scores players' screams through the microphone, so the ride sounds keep a lot of their
energy low, where mics are weak. Laptop speakers can't play much below 200 Hz either, though, so every
sound that must be heard also has some mid-range (a wheel roar, upper harmonics, a metallic clack).

Usage: python3 scripts/audio/generate_rollercoaster_sounds.py <output folder>
Needs numpy.
"""

import sys
import wave
from pathlib import Path

import numpy as np

SAMPLE_RATE = 48000
PEAK_DBFS = -3.0
RNG = np.random.default_rng(320)


# ---------------------------------------------------------------- helpers

def times(seconds):
    return np.arange(int(round(seconds * SAMPLE_RATE))) / SAMPLE_RATE


def lowpass_gain(freqs, cutoff, order=2):
    return 1.0 / np.sqrt(1.0 + (freqs / cutoff) ** (2 * order))


def highpass_gain(freqs, cutoff, order=2):
    safe = np.maximum(freqs, 1e-6)
    return 1.0 / np.sqrt(1.0 + (cutoff / safe) ** (2 * order))


def shaped_noise(num_samples, gain, remove_dc=True):
    """Noise whose spectrum is shaped by gain(freqs). Periodic over num_samples, so it loops seamlessly."""
    spectrum = np.fft.rfft(RNG.standard_normal(num_samples))
    freqs = np.fft.rfftfreq(num_samples, 1.0 / SAMPLE_RATE)
    spectrum *= gain(freqs)
    if remove_dc:
        spectrum[0] = 0.0
    signal = np.fft.irfft(spectrum, num_samples)
    return signal / (np.max(np.abs(signal)) + 1e-12)


def filtered_burst(burst, gain):
    """Filters a short one-shot signal, padded so the filter doesn't wrap the tail onto the start."""
    padded = np.concatenate([burst, np.zeros(len(burst))])
    spectrum = np.fft.rfft(padded)
    spectrum *= gain(np.fft.rfftfreq(len(padded), 1.0 / SAMPLE_RATE))
    return np.fft.irfft(spectrum, len(padded))[: len(burst)]


def loop_frequency(freq, loop_seconds):
    """Rounds a frequency so a whole number of cycles fits in the loop."""
    return round(freq * loop_seconds) / loop_seconds


def decaying_tone(t, freq, decay, end_freq=None):
    """A sine that dies away with time constant decay; glides to end_freq if given."""
    if end_freq is None:
        phase = 2 * np.pi * freq * t
    else:
        glide = freq + (end_freq - freq) * (1 - np.exp(-t / decay))
        phase = 2 * np.pi * np.cumsum(glide) / SAMPLE_RATE
    return np.sin(phase) * np.exp(-t / decay)


def fade(signal, fade_in=0.0, fade_out=0.0):
    out = signal.copy()
    if fade_in > 0:
        n = int(fade_in * SAMPLE_RATE)
        out[:n] *= np.linspace(0, 1, n)
    if fade_out > 0:
        n = int(fade_out * SAMPLE_RATE)
        out[-n:] *= np.linspace(1, 0, n)
    return out


def normalise(signal, peak_dbfs=PEAK_DBFS):
    return signal * (10 ** (peak_dbfs / 20)) / (np.max(np.abs(signal)) + 1e-12)


# ---------------------------------------------------------------- loops

def rumble():
    """
    Wheels rolling on steel: a deep body, plus a fluttering wheel roar and the hum's upper harmonics,
    so it is still heard (and still sounds deep) on laptop speakers that can't play the bass.
    """
    seconds = 4.0
    t = times(seconds)
    n = len(t)

    brown = shaped_noise(n, lambda f: lowpass_gain(f, 180, 4) / np.maximum(f, 20.0) * 20.0)
    swell = 0.8 + 0.2 * np.sin(2 * np.pi * loop_frequency(0.75, seconds) * t)

    # The hum with its harmonics up to ~460 Hz: small speakers play those, and the ear fills in the low note.
    hum_freq = loop_frequency(46, seconds)
    hum = sum((1.0 if k == 1 else 0.9 / k) * np.sin(2 * np.pi * k * hum_freq * t + 0.7 * k) for k in range(1, 11))
    hum += 0.6 * np.sin(2 * np.pi * loop_frequency(58, seconds) * t + 1.3)
    hum *= swell

    # Wheel roar: a mid band that flutters quickly, like wheels running over rough steel.
    flutter = 0.65 + 0.35 * np.sin(2 * np.pi * loop_frequency(23, seconds) * t) * (0.6 + 0.4 * shaped_noise(n, lambda f: lowpass_gain(f, 3, 2)))
    roar = shaped_noise(n, lambda f: highpass_gain(f, 250, 2) * lowpass_gain(f, 1200, 2)) * flutter

    return normalise(0.6 * brown + 0.35 * hum + 1.6 * roar), True


def wind():
    """Air rushing past: a soft, low band that swells slowly."""
    seconds = 4.0
    t = times(seconds)
    n = len(t)

    body = shaped_noise(n, lambda f: highpass_gain(f, 120, 2) * lowpass_gain(f, 700, 2))
    gust = shaped_noise(n, lambda f: lowpass_gain(f, 1.5, 2))
    swell = 0.7 + 0.15 * np.sin(2 * np.pi * loop_frequency(0.5, seconds) * t) + 0.15 * gust

    return normalise(body * swell), True


def screech():
    """Wheels squealing through a hard turn: a wavering metallic tone."""
    seconds = 3.0
    t = times(seconds)
    n = len(t)

    base = loop_frequency(1500, seconds)
    # Zero-mean, periodic wander in pitch, so the phase still lines up at the loop point.
    wander = shaped_noise(n, lambda f: lowpass_gain(f, 8, 2)) * 25.0
    phase = 2 * np.pi * np.cumsum(base + wander) / SAMPLE_RATE
    flutter = 0.6 + 0.4 * shaped_noise(n, lambda f: lowpass_gain(f, 12, 2))

    tone = np.sin(phase) + 0.35 * np.sin(2 * phase + 0.7) + 0.2 * np.sin(2.76 * phase + 1.9)
    grit = shaped_noise(n, lambda f: np.exp(-((f - base) / 150.0) ** 2))

    return normalise((tone + 0.4 * grit) * flutter), True


# ---------------------------------------------------------------- one-shots

def lift_clack():
    """One tooth of the chain lift catching the cart: a short metallic clack."""
    t = times(0.1)
    click = filtered_burst(RNG.standard_normal(len(t)) * np.exp(-t / 0.002), lambda f: highpass_gain(f, 1200, 2))
    body = (decaying_tone(t, 350, 0.025)
            + 0.6 * decaying_tone(t, 900, 0.012)
            + 0.25 * decaying_tone(t, 1400, 0.006))
    return normalise(fade(0.35 * click + body, fade_in=0.001, fade_out=0.01)), False


def rail_click():
    """A wheel rolling over a joint in the rail: a thunk with a metallic clack, so small speakers play it too."""
    t = times(0.12)
    thunk = decaying_tone(t, 110, 0.035, end_freq=90) + 0.7 * decaying_tone(t, 65, 0.05)
    clack = (decaying_tone(t, 650, 0.015) + 0.6 * decaying_tone(t, 1450, 0.008) + 0.25 * decaying_tone(t, 2300, 0.004))
    tick = filtered_burst(RNG.standard_normal(len(t)) * np.exp(-t / 0.002), lambda f: highpass_gain(f, 1000, 2) * lowpass_gain(f, 4000, 2))
    return normalise(fade(thunk + 1.8 * clack + 0.3 * tick, fade_in=0.001, fade_out=0.015)), False


def release():
    """The station brakes letting go: a clunk, then a hiss of air dying away."""
    t = times(0.7)
    n = len(t)
    clunk = decaying_tone(t, 80, 0.06) + 0.5 * decaying_tone(t, 160, 0.04)
    clunk += 0.4 * filtered_burst(RNG.standard_normal(n) * np.exp(-t / 0.01), lambda f: lowpass_gain(f, 800, 2))

    high_hiss = filtered_burst(RNG.standard_normal(n), lambda f: highpass_gain(f, 2500, 2) * lowpass_gain(f, 6000, 2))
    low_hiss = filtered_burst(RNG.standard_normal(n), lambda f: highpass_gain(f, 900, 2) * lowpass_gain(f, 2500, 2))
    hiss_env = np.clip((t - 0.03) / 0.02, 0, 1) * np.exp(-np.maximum(t - 0.05, 0) / 0.18)
    falling = np.clip(t / 0.5, 0, 1)
    hiss = ((1 - falling) * high_hiss + falling * low_hiss) * hiss_env

    return normalise(fade(clunk + 0.35 * hiss, fade_in=0.001, fade_out=0.05)), False


def brake():
    """The cart braking at the end: a clamp thud, a long hiss and a fading squeal."""
    t = times(1.6)
    n = len(t)
    thud = decaying_tone(t, 55, 0.08) + 0.6 * decaying_tone(t, 110, 0.06)

    hiss = filtered_burst(RNG.standard_normal(n), lambda f: highpass_gain(f, 1000, 2) * lowpass_gain(f, 4000, 2))
    hiss_env = np.clip(t / 0.05, 0, 1) * np.clip((1.6 - t) / 1.4, 0, 1) ** 1.5

    squeal_freq = 900 + 12 * np.sin(2 * np.pi * 5.5 * t) - 60 * t
    squeal = np.sin(2 * np.pi * np.cumsum(squeal_freq) / SAMPLE_RATE)
    squeal_env = np.clip((t - 0.15) / 0.2, 0, 1) * np.clip((1.3 - t) / 0.6, 0, 1)

    return normalise(fade(thud + 0.25 * hiss * hiss_env + 0.12 * squeal * squeal_env, fade_out=0.1)), False


SOUNDS = {
    "S_Coaster_Rumble": rumble,
    "S_Coaster_Wind": wind,
    "S_Coaster_Screech": screech,
    "S_Coaster_LiftClack": lift_clack,
    "S_Coaster_RailClick": rail_click,
    "S_Coaster_Release": release,
    "S_Coaster_Brake": brake,
}


# ---------------------------------------------------------------- output

def write_wav(path, signal):
    pcm = np.clip(np.round(signal * 32767), -32768, 32767).astype("<i2")
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(SAMPLE_RATE)
        out.writeframes(pcm.tobytes())


def describe(name, signal, is_loop):
    peak_db = 20 * np.log10(np.max(np.abs(signal)) + 1e-12)
    rms_db = 20 * np.log10(np.sqrt(np.mean(signal ** 2)) + 1e-12)
    power = np.abs(np.fft.rfft(signal)) ** 2
    freqs = np.fft.rfftfreq(len(signal), 1.0 / SAMPLE_RATE)
    low_share = power[freqs < 300].sum() / power.sum()
    line = f"{name:22s} {len(signal) / SAMPLE_RATE:4.2f} s  peak {peak_db:6.1f} dBFS  rms {rms_db:6.1f} dBFS  below 300 Hz {low_share:5.0%}"
    if is_loop:
        # The jump at the loop point, compared with the largest step between samples inside the clip.
        # Up to 1.0 means the loop point is no bigger than an ordinary step: no click.
        seam = abs(signal[0] - signal[-1]) / (np.max(np.abs(np.diff(signal))) + 1e-12)
        line += f"  loop seam {seam:4.2f} of the largest step"
    print(line)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)

    out_dir = Path(sys.argv[1])
    out_dir.mkdir(parents=True, exist_ok=True)

    for name, make in SOUNDS.items():
        signal, is_loop = make()
        write_wav(out_dir / f"{name}.wav", signal)
        describe(name, signal, is_loop)

    print(f"Wrote {len(SOUNDS)} files to {out_dir}")


if __name__ == "__main__":
    main()

# Importing (editor closed), from the project folder, with an import settings JSON such as
#   {"ImportGroups": [{"GroupName": "Rollercoaster", "FileNames": ["<out>/S_Coaster_Rumble.wav", ...],
#                      "DestinationPath": "/Game/Minigames/Rollercoaster/Sounds", "bReplaceExisting": true}]}
# run
#   "<UE_5.8>/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PWD/ChaosCarnival.uproject" \
#       -run=ImportAssets -importsettings=<json> -nosourcecontrol -unattended -nullrhi -stdout
# The three loops are set to loop by ARollercoasterCart when it plays them.
