# TODO

## Next Features (Priority Order)

1. [done] Real data pump framing
- [done] Replace starter symbol framing with a robust bitstream pipeline: scrambler, symbol decisions, CRC/FCS, and packet reassembly.
- [done] Add explicit carrier-up/down and retrain triggers.
- Outcome: stable byte transport instead of demo-level data symbols.

2. [done] Call negotiation state machine
	- [done] Auto-detect originator/answerer role: silent 300 ms RX window; CI (1300 Hz) heard → ANSWERER; timeout → ORIGINATOR.
	- [done] ANSWERER path: TX 2100 Hz ANSam with 15 Hz AM envelope for 3.3 s, then TRAINING.
	- [done] ORIGINATOR path: TX 1300 Hz CI; detect ANSam → TRAINING; 3 s no-response → retry LISTEN.
	- [done] TRAINING phase: TX S1 scrambled-1s at role carrier (originator 1200 Hz, answerer 2400 Hz) for 600 ms → DATA.
	- [done] V.22 carrier split: originator TX 1200 Hz / RX 2400 Hz; answerer TX 2400 Hz / RX 1200 Hz.
	- [done] Retrain goes back to TRAINING (same role), not full re-negotiate.
	- [done] `dsp_phase` and `dsp_role` exposed in HTTP /api/status JSON.
	- [done] Failure reason codes in runtime + API: `no_ci`, `no_ansam`, `ansam_am_invalid`.
	- [done] ANSam AM qualification: require envelope variation before CI_TX accepts ANSam and transitions to TRAINING.
	- [done] CI retry counter exported in API (`dsp_ci_retry_count`).
	- Follow-up tuning (post-MVP): tighten ANSam AM detector thresholds using real call captures; add explicit timeout/no-ANSam reason histogram (not just last failure).
	- Outcome: deterministic V.22-aligned handshake with correct FDD carrier frequencies.

3. Error correction and interleaving
- Add a lightweight FEC path and optional interleaver depth.
- Make it toggleable per profile for A/B testing.
- Outcome: better resilience on noisy audio paths (especially SIP bridges).

4. Adaptive gain and noise metrics
- Add AGC and noise-floor estimation for RX.
- Add SNR, BER estimate, symbol confidence, and drop counters in status.
- Outcome: easier tuning and better reliability across hosts.

5. Control/API quality upgrade
- Add profile endpoints (safe, performance, debug), persistent config, and a rolling event-log endpoint.
- Keep API-first control now that HID is removed.
- Outcome: easier remote operation and repeatable test setups.

6. Automated host interop test harness
- Script end-to-end tests for enumeration, DHCP lease, HTTP control, and audio-path sanity.
- Add pass/fail checks after flash.
- Outcome: faster iteration and fewer regressions.
