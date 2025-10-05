#!/usr/bin/env python3
"""
Simple USB Audio loopback tester for baudpunk.

Plays short sine bursts at regular intervals while recording the host input, then
uses cross-correlation to estimate round-trip latency and a simple SNR-like metric.

Dependencies: sounddevice, numpy, scipy
"""
import argparse
import time
import csv

import numpy as np
import sounddevice as sd
from scipy.signal import correlate


def make_pulse(freq, pulse_dur, fs):
    t = np.arange(int(pulse_dur * fs)) / fs
    window = np.hanning(len(t))
    return (np.sin(2 * np.pi * freq * t) * window).astype(np.float32)


def build_play_buffer(pulse, fs, interval, total_duration):
    n_samples = int(total_duration * fs)
    out = np.zeros(n_samples, dtype=np.float32)
    step = int(interval * fs)
    pulse_len = len(pulse)
    positions = []
    for start in range(0, n_samples - pulse_len, step):
        out[start:start + pulse_len] += pulse
        positions.append(start)
    return out, positions


def detect_pulses(recorded, pulse):
    # cross-correlate recorded with pulse template
    corr = correlate(recorded, pulse, mode='full')
    # corr peak corresponds to offset = index - (len(pulse)-1)
    return corr


def find_peaks_for_positions(recorded, pulse, positions, fs):
    corr = detect_pulses(recorded, pulse)
    offset_base = len(pulse) - 1
    results = []
    for pos in positions:
        # Search around expected location for robust detection
        search_center = pos + offset_base
        # window +- 0.5*interval in samples (coarse)
        window = int(0.5 * len(pulse))
        lo = max(0, search_center - window)
        hi = min(len(corr), search_center + window)
        if lo >= hi:
            continue
        local = corr[lo:hi]
        peak_idx = np.argmax(np.abs(local))
        peak_global = lo + peak_idx
        detected_sample = peak_global - offset_base
        peak_val = local[peak_idx]
        results.append((pos, detected_sample, peak_val))
    return results


def run_test(args):
    fs = args.sample_rate
    sd.default.samplerate = fs
    sd.default.channels = 1

    pulse = make_pulse(args.freq, args.pulse_duration, fs)
    play_buf, positions = build_play_buffer(pulse, fs, args.interval, args.duration)

    print(f"Playing {len(positions)} pulses over {args.duration}s at {fs}Hz")

    # Play and record simultaneously
    recorded = sd.playrec(play_buf, samplerate=fs, channels=1, dtype='float32')
    sd.wait()
    recorded = np.squeeze(recorded)

    detections = find_peaks_for_positions(recorded, pulse, positions, fs)

    # Compute latencies in milliseconds
    rows = []
    for sent_pos, detected_pos, peak in detections:
        if detected_pos is None:
            continue
        latency_samples = detected_pos - sent_pos
        latency_ms = 1000.0 * latency_samples / fs
        rows.append({
            'sent_sample': int(sent_pos),
            'detected_sample': int(detected_pos),
            'latency_ms': float(latency_ms),
            'peak': float(peak)
        })

    if args.log:
        with open(args.log, 'w', newline='') as csvf:
            writer = csv.DictWriter(csvf, fieldnames=['sent_sample', 'detected_sample', 'latency_ms', 'peak'])
            writer.writeheader()
            for r in rows:
                writer.writerow(r)
        print(f"Wrote results to {args.log}")

    if rows:
        latencies = [r['latency_ms'] for r in rows]
        print(f"Detected {len(rows)} pulses. latency: mean={np.mean(latencies):.2f}ms std={np.std(latencies):.2f}ms")
    else:
        print("No pulses detected. Check device connections and host audio routing.")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Baudpunk host-side USB audio loopback tester')
    parser.add_argument('--duration', type=float, default=5.0, help='Total test duration in seconds')
    parser.add_argument('--sample-rate', type=int, default=48000, help='Sample rate in Hz')
    parser.add_argument('--freq', type=float, default=1000.0, help='Pulse tone frequency in Hz')
    parser.add_argument('--pulse-duration', type=float, default=0.02, help='Pulse duration in seconds')
    parser.add_argument('--interval', type=float, default=0.5, help='Interval between pulses in seconds')
    parser.add_argument('--log', type=str, default='loopback_results.csv', help='CSV file to write results')
    args = parser.parse_args()

    try:
        run_test(args)
    except Exception as e:
        print('Error running test:', e)
        raise
