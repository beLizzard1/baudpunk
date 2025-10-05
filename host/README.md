Baudpunk host loopback test

This folder contains a small Python script to exercise the USB Audio loopback functionality
on the device. The script plays short pulses and records from the host input while
measuring round-trip latency using cross-correlation.

Requirements
- Python 3.8+
- PortAudio (system dependency)
- Python packages listed in `requirements.txt`

Quickstart

1. Install system dependency (Debian/Ubuntu):

```bash
sudo apt-get install libportaudio2 libportaudiocpp0 portaudio19-dev
```

2. Create a virtualenv and install Python deps:

```bash
python3 -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt
```

3. Run the loopback test (adjust sample rate and device selection as needed):

```bash
python host/loopback_test.py --duration 10 --sample-rate 48000 --freq 1000 --interval 0.5 --log loopback_results.csv
```

What to expect
- The script will play a sequence of short pulses and record simultaneously.
- It writes `loopback_results.csv` containing per-pulse detected latency and peak correlation.
- On a working USB Audio loopback, you should see consistent latency values (ms-scale).

Troubleshooting
- Host device selection: by default this script uses the system default input/output devices. If your board exposes separate devices or you need a specific device, configure `sounddevice.default.device` or set the `--device` flag by modifying the script.
- Permissions: on Linux you may need to add your user to the audio group or run with appropriate permissions.
- Sample rate mismatch: ensure the board and host agree on the sample rate (48kHz is common for USB audio).

Next steps
- Integrate this test into a small CI job that runs static checks and optionally a smoke test when hardware is present.
- Add a richer host-side tool that can stream arbitrary modem waveforms and verify framing and payloads.
