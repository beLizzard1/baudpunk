# baudpunk

baudpunk is an ESP32-S3 TinyUSB composite gadget that combines:

- USB Audio (telephony profile)
- USB CDC-NCM networking

The current firmware is aimed at modem-style DSP experimentation over USB audio, while exposing a management network/API channel over NCM.

## Current Firmware Features

- ESP-IDF 5.4 build target: `esp32s3`
- Composite USB descriptors: `Audio + CDC-NCM`
- Fixed telephony USB audio profile: 8 kHz, mono, 16-bit PCM
- DSP pipeline in the USB audio path using `esp-dsp`
- Modem state machine phases: `listen`, `ansam`, `data`
- Data-mode symbol block (starter BPSK/PRBS path for bring-up)
- Two test loopback modes:
	- data-symbol loopback
	- direct audio loopback
- HTTP control/status API on the USB management network
- Embedded DHCP server for host IP assignment

## Networking Model

- Device management subnet: `172.16.42.0/24`
- Device IP: `172.16.42.1`
- DHCP lease pool: `172.16.42.2` to `172.16.42.4`
- Default profile: full-routing (`management_only = false`), so DHCP advertises router and DNS as `172.16.42.1`

Notes:

- The firmware currently serves as a management endpoint on USB NCM.
- It does not yet implement full WAN/NAT forwarding behavior.

## HTTP API

Base endpoint is the device management IP (typically `http://172.16.42.1`).

### Status

- `GET /api/status`

Returns:

- USB/device state
- RX counters
- DSP phase and metrics
- loopback mode flags
- network snapshot:
	- device IP/netmask/gateway/router/DNS
	- DHCP readiness
	- active lease count
	- per-lease IP, MAC, lease seconds, active flag

### Link and Mode Control

- `POST /api/link/up`
- `POST /api/link/down`
- `POST /api/mode/audio`
- `POST /api/mode/base`
- `POST /api/routing/management`
- `POST /api/routing/full`

### DSP Loopback Control

- `POST /api/dsp/loopback/data/on`
- `POST /api/dsp/loopback/data/off`
- `POST /api/dsp/loopback/audio/on`
- `POST /api/dsp/loopback/audio/off`

## USB Layout

Interfaces:

- Audio Control
- Audio Streaming OUT
- Audio Streaming IN
- CDC-NCM Control
- CDC-NCM Data

Endpoint allocation:

- `0x04` Audio OUT isochronous
- `0x84` Audio IN isochronous
- `0x81` NCM notification IN
- `0x02` NCM bulk OUT
- `0x82` NCM bulk IN

## Build and Flash

Prerequisites:

- ESP-IDF 5.x toolchain
- ESP32-S3 with USB device support

Build:

```bash
source "$HOME/esp/v5.4.1/esp-idf/export.sh"
idf.py set-target esp32s3
idf.py build
```

Flash:

```bash
idf.py -p /dev/ttyACM0 flash
```

Monitor:

```bash
idf.py -p /dev/ttyACM0 monitor
```

If flashing fails with a serial lock error, stop any existing monitor process first.

## Vendored TinyUSB Override Workflow

The build does not mutate files under `components/tinyusb/src`.

Instead, local TinyUSB fixes are compiled from project-owned override files:

- `third_party/tinyusb_overrides/src/portable/espressif/esp32sx/dcd_esp32sx.c`
- `third_party/tinyusb_overrides/lib/networking/dhserver.c`

This keeps the TinyUSB submodule clean on disk during configure/build while still allowing local fixes.
As of this revision, these overrides remain intentionally separate from upstream TinyUSB while we validate behavior on ESP32-S3 + UAC2/NCM.

## State Machines & Program Flow

### System Boot and Audio Path

```mermaid
flowchart TD
    A([Power-on / Reset]) --> B[ESP-IDF init\nNVS · PSRAM · RTC mode read]
    B --> C{USB mode?}
    C -- base --> D[NCM only\ndescriptors]
    C -- audio --> E[NCM + UAC2\ndescriptors]
    D & E --> F[TinyUSB task start]
    F --> G[USB enumeration\nhost assigns NCM interface]
    G --> H[lwIP netif up\nDHCP server · 172.16.42.x]
    H --> I[HTTP API task\nport 80]

    E --> J[USB Audio host opens\nisochronous IN/OUT]
    J --> K[UAC2 audio callback\n8 kHz PCM frames]
    K --> L[baudpunk_modem_dsp_process_i16]
    L --> M[RX voiceband filter HPF/LPF]
    M --> N{DSP phase}
    N -- LISTEN --> O[Detect CI 1300 Hz\nor timeout → CI_TX]
    N -- CI_TX --> OA[TX 1300 Hz CI\ndetect ANSam → TRAINING]
    N -- ANSAM_TX --> P[TX 2100 Hz ANSam\n15 Hz AM · 3.3 s → TRAINING]
    N -- TRAINING --> PT[TX S1 scrambled-1s\nat role carrier · 600 ms]
    N -- DATA --> Q[BPSK RX demod\nBPSK TX at role carrier]
    Q --> R[Frame parser]
    Q --> S[Frame builder → TX]
    R --> T[NCM / lwIP data plane]
    S --> T
    T --> L
```

### Modem Phase State Machine

```mermaid
stateDiagram-v2
    [*] --> LISTEN

    note right of LISTEN
        Silent RX window (300 ms)
        All detection, no TX
    end note

    LISTEN --> CI_TX    : no CI heard in 300 ms\nrole = ORIGINATOR
    LISTEN --> ANSAM_TX : CI (1300 Hz) detected\nfrom remote\nrole = ANSWERER

    CI_TX --> CI_TX     : TX 1300 Hz CI\nno ANSam yet
    CI_TX --> TRAINING  : ANSam (2100 Hz) detected\nfrom answerer
    CI_TX --> LISTEN    : 3 s timeout, no response\nrole reset to UNKNOWN

    ANSAM_TX --> TRAINING : 3.3 s ANSam TX elapsed

    TRAINING --> DATA : 600 ms S1 training elapsed\nORIGINATOR→ carrier 1200 Hz TX / 2400 Hz RX\nANSWERER → carrier 2400 Hz TX / 1200 Hz RX

    DATA --> DATA     : carrier OK · frames OK
    DATA --> TRAINING : carrier-drop retrain\n(60 consecutive weak symbols)\nOR error-burst retrain\n(6 consecutive frame errors)
```

### RX Frame Parser FSM

```mermaid
stateDiagram-v2
    [*] --> WAIT_SYNC

    WAIT_SYNC --> WAIT_SYNC : bit shift into 16-bit window\nno sync word match
    WAIT_SYNC --> LEN : sync word 0xDDAA matched

    LEN --> WAIT_SYNC : len == 0 or len > 32\n(frame error · streak++)
    LEN --> PAYLOAD : 0 < len ≤ 32

    PAYLOAD --> PAYLOAD : accumulate descrambled bytes\nupdate CRC
    PAYLOAD --> CRC_LO : payload_index == expected_len

    CRC_LO --> CRC_HI : latch CRC low byte

    CRC_HI --> WAIT_SYNC : CRC mismatch\n(frame error · streak++)
    CRC_HI --> WAIT_SYNC : CRC OK\n(rx_bytes += len\nvalid streak++\nsync_locked if streak ≥ 4)
```

### Carrier Detection Hysteresis

```mermaid
flowchart LR
    S([per-symbol decision]) --> P{carrier_power}
    P -- "≥ PWR_UP\n(1 200 000)" --> GI[good_symbols++\nbad_symbols = 0]
    P -- "≤ PWR_DOWN\n(220 000)" --> BI[bad_symbols++\ngood_symbols--]
    P -- middle band --> SKIP([no change])

    GI --> CD{"good_symbols\n≥ 18?"}
    CD -- yes --> ACQ[carrier_detected = true]
    CD -- no --> ACQ2[carrier_detected = false]

    BI --> RT{"carrier_detected AND\nbad_symbols ≥ 60?"}
    RT -- yes --> RETRAIN[retrain_events++\nenter ANSAM phase]
    RT -- no --> CONT([continue DATA])
```

### System Requirements

```mermaid
requirementDiagram

    requirement USB_COMPOSITE {
        id: REQ-1
        text: Device shall enumerate as a USB composite device with Audio and CDC-NCM interfaces.
        risk: high
        verifymethod: inspection
    }

    interfaceRequirement USB_AUDIO {
        id: REQ-1.1
        text: Device shall provide a UAC2 telephony audio interface at 8 kHz mono 16-bit PCM.
        risk: medium
        verifymethod: test
    }

    interfaceRequirement USB_NCM {
        id: REQ-1.2
        text: Device shall provide a CDC-NCM network interface for management traffic.
        risk: medium
        verifymethod: test
    }

    functionalRequirement DHCP {
        id: REQ-2
        text: Device shall assign host IPs via embedded DHCP in the 172.16.42.0/24 subnet.
        risk: low
        verifymethod: test
    }

    functionalRequirement HTTP_API {
        id: REQ-3
        text: Device shall expose a JSON HTTP API for status and control on port 80.
        risk: low
        verifymethod: test
    }

    functionalRequirement MODEM_DSP {
        id: REQ-4
        text: Device shall run a BPSK soft-modem DSP pipeline over the USB audio path.
        risk: high
        verifymethod: demonstration
    }

    performanceRequirement CARRIER_DETECT {
        id: REQ-4.1
        text: DSP shall acquire carrier after 18 good symbols and drop it after 60 consecutive weak symbols.
        risk: medium
        verifymethod: analysis
    }

    functionalRequirement FRAMING {
        id: REQ-4.2
        text: DSP shall frame data with a 16-bit sync word, LFSR payload scrambler, and CRC-16 FCS.
        risk: medium
        verifymethod: test
    }

    functionalRequirement RETRAIN {
        id: REQ-4.3
        text: DSP shall trigger retrain on 6 consecutive frame errors or on carrier drop.
        risk: medium
        verifymethod: test
    }

    designConstraint DUAL_MODE {
        id: REQ-5
        text: USB mode (base / audio) shall be selectable via API and persisted across reboot in RTC memory.
        risk: low
        verifymethod: inspection
    }

    element TinyUSB {
        type: component
        docref: components/tinyusb
    }

    element lwIP {
        type: component
        docref: managed_components
    }

    element modem_dsp {
        type: module
        docref: main/modem_dsp.c
    }

    element usb_http_api {
        type: module
        docref: main/usb_http_api.c
    }

    element tinyusb_cdc_echo {
        type: module
        docref: main/tinyusb_cdc_echo.c
    }

    USB_COMPOSITE - contains -> USB_AUDIO
    USB_COMPOSITE - contains -> USB_NCM
    MODEM_DSP - contains -> CARRIER_DETECT
    MODEM_DSP - contains -> FRAMING
    MODEM_DSP - contains -> RETRAIN

    TinyUSB - satisfies -> USB_COMPOSITE
    TinyUSB - satisfies -> USB_AUDIO
    TinyUSB - satisfies -> USB_NCM
    lwIP - satisfies -> DHCP
    usb_http_api - satisfies -> HTTP_API
    modem_dsp - satisfies -> MODEM_DSP
    modem_dsp - satisfies -> CARRIER_DETECT
    modem_dsp - satisfies -> FRAMING
    modem_dsp - satisfies -> RETRAIN
    tinyusb_cdc_echo - satisfies -> DUAL_MODE
```

## Important Constraints / WIP

- This is still a development modem path, not a full V.90/V.92 implementation.
- Framing/encoding/negotiation layers are still in progress.
- USB audio is currently implemented through the vendored TinyUSB UAC2-oriented path.

## Key Files

- `main/tinyusb_cdc_echo.c` (TinyUSB runtime, control glue, DSP integration)
- `main/modem_dsp.c` and `main/modem_dsp.h` (DSP/modem state machine)
- `main/usb_lwip_netif.c` and `main/usb_lwip_netif.h` (USB NCM + DHCP + lwIP netif)
- `main/usb_http_api.c` (HTTP status/control API)
- `components/tinyusb/include/tusb_config.h` (TinyUSB feature/profile configuration)

## License

MIT. See `LICENSE`.
