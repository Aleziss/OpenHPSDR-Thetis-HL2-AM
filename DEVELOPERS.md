# Developer notes — Thetis AM (VA2CST edition)

This document explains **why** the code was changed the way it was. To see **what** changed line by line, read the patch files in [`patches/`](patches/).

- Base: OpenHPSDR Thetis, MI0BOT fork, **2.10.3.15** (Hermes-Lite 2, protocol 1)
- Every change is marked with `VA2CST` comments. Search for `VA2CST` to find them all.
- Rule for all changes: **existing behaviour is unchanged unless the new option is turned on**, the signal sent to the radio is never modified by the monitor features, and PureSignal must keep working.

---

## Contents

1. [Patch files](#1-patch-files)
2. [Which binary contains what](#2-which-binary-contains-what)
3. [HL2 IO Board / ATU](#3-hl2-io-board--atu)
4. [AM modulator: asymmetry and carrier control](#4-am-modulator-asymmetry-and-carrier-control)
5. [Monitor: mono](#5-monitor-mono)
6. [Monitor: pre-PureSignal tap](#6-monitor-pre-puresignal-tap)
7. [UI and settings plumbing](#7-ui-and-settings-plumbing)
8. [New exported functions](#8-new-exported-functions)
9. [Test procedure](#9-test-procedure)
10. [Known behaviours and limits](#10-known-behaviours-and-limits)

---

## 1. Patch files

| File | From → to | Content |
|---|---|---|
| `patches/1-hl2-io-board.patch` | stock 2.10.3.15 → IO Board version | ATU timeout, SHIFT+TUN bypass, hardware TUNE button, CAT and MIDI commands |
| `patches/2-am-and-monitor.patch` | IO Board version → AM version | AM asymmetry, AMC/DCC, mono monitor, pre-PS monitor, MON right-click |
| `patches/all-changes-vs-2.10.3.15.patch` | stock 2.10.3.15 → AM version | Both of the above together |

Apply on a clean 2.10.3.15 tree (from the folder that contains `Project Files`):

```
git apply --check patches/all-changes-vs-2.10.3.15.patch
git apply patches/all-changes-vs-2.10.3.15.patch
```

`Console/VersionInfo.cs` is left out on purpose: it is rewritten by the build.

---

## 2. Which binary contains what

| Binary | Source files changed |
|---|---|
| `Thetis.exe` | `Console/console.cs`, `console.Designer.cs`, `setup.cs`, `setup.designer.cs`, `radio.cs`, `dsp.cs`, `cmaster.cs`, `Midi2CatCommands.cs`, `CAT/CATCommands.cs`, `CAT/CATParser.cs`, `CAT/CATStructs.xml` |
| `wdsp.dll` | `wdsp/ammod.c`, `ammod.h`, `TXA.c`, `main.c`, `iobuffs.c` |
| `ChannelMaster.dll` | `ChannelMaster/cmaster.c`, `cmaster.h`, `sidetone.h` |

The three binaries must be replaced **together**. The new `Thetis.exe` imports functions that do not exist in the stock DLLs, so a mixed set will fail when the setting is applied.

---

## 3. HL2 IO Board / ATU

File: `Console/console.cs`, around `AutoTuningHL2()`.

### Timeout

`TUNE_TIMEOUT` goes from 125 (~20 s) to **225 (~35 s)**. It has to be longer than the IO Board firmware's own tune timeout (30 s for the `0xFD` tuner), so that the firmware reports the result before Thetis gives up. Slow tuners such as the LDG AT-1000 Pro II need this.

### SHIFT+TUN = tuner reset / bypass

A new state `AutoTuneState.Bypass` is added. On SHIFT+TUN (or the CAT/MIDI equivalent), on the next idle I²C cycle Thetis writes `2` to `REG_ANTENNA_TUNER`. The IO Board firmware then makes a 70 ms START pulse: pass-through on an AH-4, toggles bypass on an LDG. **No RF is sent**, and TUN is released right away.

### Hardware TUNE button

The KEY line (In2, bit `0x04` of `REG_INPUT_PINS`) is polled on each idle I²C cycle. A HIGH→LOW transition while idle starts an auto tune exactly as if TUN had been clicked. `key_was_high` makes sure only a real transition triggers it (an external pull-up is required on KEY). While KEY stays LOW during tuning, RF is kept on through `AutoTuningHL2(ProtocolEvent.RequestRF)`.

`REG_INPUT_PINS` is now read once per cycle and the same value is reused for the LED strip (before, it was read a second time).

### Remote control (CAT and MIDI)

| Command | Action |
|---|---|
| `ZZTT1;` | Start an IO Board auto tune (same as CTRL+TUN) |
| `ZZTT0;` | Stop an auto tune in progress |
| `ZZTT;` | Returns `1` while an auto tune is in progress |
| `ZZTY1;` | Tuner reset/bypass (same as SHIFT+TUN); read always returns `0` |

MIDI: `HL2AutoTune` and `HL2TunerResetBypass` in `Midi2CatCommands.cs` (any press triggers, release is ignored).

All remote requests go through `HL2TunerRequest(bool bypass)`, which:

- marshals to the UI thread (`BeginInvoke`), because CAT and MIDI run on other threads;
- does nothing unless the radio is an HL2, the IO Board is present, power is on, TUN is off and no auto tune is running. Without this check, a remote request could start a plain TUN carrier;
- stores the request in `hl2_remote_request` and then sets `chkTUN.Checked`, so it follows **exactly the same path as a mouse click**. `AutoTuningHL2(Start)` reads the request once and clears it.

---

## 4. AM modulator: asymmetry and carrier control

Files: `wdsp/ammod.c`, `wdsp/ammod.h`.

### Original code untouched when off

The stock AM loop is kept as is in an `else` branch. The new path is used only when `asym_run` or `cc_mode` is set. With both off, the output is bit-for-bit the stock output.

### The new AM path, per sample

```
x   = audio sample (I)
c   = carrier level (c_level), possibly reduced by carrier control
s   = a_level * x                      // same scaling as stock
if asymmetry on and x >= 0:  s *= pos_peak
else if s < -neg_limit * c:  s = -neg_limit * c
env = clamp(c + s, 0, 1)
out = mult * env                       // same 1/sqrt(2) as stock
```

- **Same scaling as stock** (`c_level + a_level * x`), so the negative half is identical to "off" until it reaches the limit. This was checked on the scope: negative peaks unchanged, positive peaks exactly ×1.50 at 150 %.
- The negative limit is relative to the **effective** carrier `c`. When carrier control lowers the carrier, the limit follows, so the envelope never pinches off.
- Safety clamp 0…1: the envelope can never go negative (phase reversal) or above full scale.

### Carrier control (AMC / DCC)

An envelope follower on `|x|` with separate attack and release:

```
coef = exp(-1 / (rate * time))
env  = coef * env + (1 - coef) * |x|   // attack coef if rising, release coef if falling
```

- **AMC** (`cc_mode = 1`): `c *= 1 - depth * env`, so the carrier goes down on loud audio.
- **DCC** (`cc_mode = 2`): `c *= 1 - depth * (1 - env)`, so the carrier goes down on silence.
- Depth is set in dB and stored as the linear fraction removed: `1 - 10^(-dB/20)` (3 dB → 0.292).
- Coefficients are recalculated in `setSamplerate_ammod()` and in the attack/release setters (`calc_cc_ammod`), using `ch[channel].dsp_rate`.
- `flush_ammod()` and a mode change reset the follower state, so no old envelope carries over into a new transmission.

All setters take `ch[channel].csDSP`, like the stock `SetTXAAMCarrierLevel`.

---

## 5. Monitor: mono

File: `ChannelMaster/cmaster.c`, in the transmitter processing, just before `xMixAudio(... out[2])`.

`out[2]` is ChannelMaster's **private monitor copy**: it is mixed into the audio output and never interleaved or sent to the radio. Copying I into Q there (`mon[2n+1] = mon[2n]`) makes the monitor mono without touching `out[0]` (the TX signal).

The flag is a `volatile long` in the transmitter struct, set with `_InterlockedExchange` from `SetMonitorMono()`, because the UI thread and the audio thread both use it.

---

## 6. Monitor: pre-PureSignal tap

This is the most delicate change. It is described in detail so that it is not "simplified" back into the versions that clicked.

### The problem

With PureSignal correcting, the stock monitor plays the **predistorted** signal (after `xiqc`), which sounds rough. We want to hear the signal **before** `xiqc`, while the radio still gets the corrected signal.

### Signal path

```
               TXA (wdsp/TXA.c, DSP thread)
 mic ─► ... ─► ammod ─► ... ─► uslew ─► ALC meter ─► siphon
                                                       │
                                     premon_capture ◄──┤  (copy + resample to output rate)
                                                       ▼
                                                    xiqc  (PureSignal)
                                                       ▼
                                                 cfir ─► rsmpout ─► outbuff
                                                                      │
 wdspmain (main.c):  dexchange: outbuff ─► r2[idx]                    │
                     premon_to_r2: copy ─► r2_shadow[idx]   (same idx)│
                                                                      ▼
 fexchange0 (iobuffs.c):  r2[outidx] ──(downslew gains)──► out  ─► radio (out[0])
                          r2_shadow[outidx] ──(same gains)──► monout
                                                                      │
 cmaster.c:  GetTXAPreIQCMonitor ─► out[2] (monitor only) ─► mono? ─► xMixAudio
```

### Why a shadow of the r2 ring

There were three versions:

1. **Separate ring buffer** for the monitor copy → audible **click** in AM at TX→RX. The copy had a different latency and was not ramped down like the real output.
2. **Fade-out plus a delay block** → click reduced but still there, and the latency was only approximately matched.
3. **Shadow of the WDSP output ring `r2`** → no click. This is the current version.

The idea of version 3: the monitor copy goes through **the same buffering as the real output**.

- In `wdspmain`, `r2_inidx` is saved before `dexchange()`. Right after it, `premon_to_r2()` writes the monitor copy into the shadow ring at that same index. Both blocks at that index come from the same previous `xtxa()` run, so they stay paired.
- In `fexchange0`, before `r2_outidx` moves, `premon_from_r2()` reads the shadow at the same `r2_outidx`.
- When the real output is being ramped down (`downflag` set), `premon_downslew_gains()` runs **a copy** of the `downslew0` state machine on local variables and gives the gain that `downslew0` is about to apply to each sample. The monitor gets the same gains, so the TX→RX ramp is identical. The real slew state is never modified.
- Mode 0 (no data / error) outputs zeros, mode 1 is a plain copy, mode 2 is copy × gains: the same three cases as the real output.

Result: same latency, same ramp, same zeros as `out[0]`, so no added click.

### Safety and fallback

- The tap is fully inactive when `SetTXAPreIQCMonitorRun(…, 0)`. `premon_gainbuf()` returns NULL and nothing else runs.
- `GetTXAPreIQCMonitor()` returns 0 and leaves `out[2]` **unchanged** if no block is ready or if its size doesn't match. In that case the monitor falls back to the stock post-PS signal for that block instead of playing garbage.
- Not used in CW: `out[2]` then holds the sidetone (`psidetone[tx]->run_st`), so `sidetone.h` exports `psidetone[]`.
- Buffers are (re)allocated when `dsp_size`, `dsp_rate`, `out_rate` or the ring size change. Everything is protected by a per-channel `CRITICAL_SECTION`. Init, destroy and flush are hooked into `create_txa` / `destroy_txa` / `flush_txa`.
- Turning the tap on or off clears the shadow ring, so no old audio is played.

---

## 7. UI and settings plumbing

The new settings follow the usual Thetis pattern:

`setup.designer.cs` (controls) → `setup.cs` (`_ValueChanged` / `_CheckedChanged` handlers, also called in the "force all" section at startup) → `radio.cs` (properties with `_dsp` shadow and `update` / `force` logic) → `dsp.cs` (`DllImport`) → `wdsp.dll`.

The monitor checkboxes call `cmaster.SetMonitorMono` / `SetMonitorPrePS` directly (`ChannelMaster.dll`).

| UI | Location | Default |
|---|---|---|
| AM Transmit Asymmetry (Enable, Positive peak %, Negative limit %) | Setup → DSP → AM/SAM | off, 150 %, 95 % |
| AM Carrier Control (Mode, Depth dB, Attack ms, Release ms) | Setup → DSP → AM/SAM | Off, 3, 5, 300 |
| Mono (I only), Pre-PS | Setup → Transmit → Monitor | both checked |
| Right-click on MON | Main window | opens Setup → Transmit |

The percentages are converted to ratios in `setup.cs` (150 % → 1.5). The settings are disabled (greyed out) when their feature is off.

---

## 8. New exported functions

### wdsp.dll

| Function | Arguments |
|---|---|
| `SetTXAAMAsymRun` | `int channel, int run` |
| `SetTXAAMAsymPosPeak` | `int channel, double ratio` (1.0–3.0) |
| `SetTXAAMAsymNegLimit` | `int channel, double ratio` (0.5–1.0) |
| `SetTXAAMCarrierCtrlMode` | `int channel, int mode` (0 off, 1 AMC, 2 DCC) |
| `SetTXAAMCarrierCtrlDepth` | `int channel, double dB` |
| `SetTXAAMCarrierCtrlAttack` | `int channel, double ms` |
| `SetTXAAMCarrierCtrlRelease` | `int channel, double ms` |
| `SetTXAPreIQCMonitorRun` | `int channel, int run` |
| `GetTXAPreIQCMonitor` | `int channel, int nsamples, double* out` → returns `nsamples` or 0 |

Internal (not exported): `premon_to_r2`, `premon_gainbuf`, `premon_from_r2`.

### ChannelMaster.dll

| Function | Arguments |
|---|---|
| `SetMonitorMono` | `int xmtr_id, int mono` |
| `SetMonitorPrePS` | `int xmtr_id, int on` |

---

## 9. Test procedure

After any change in this area:

1. **PureSignal still works:** status "Correcting", feedback about 146, AmpView unchanged from before.
2. **Stock behaviour when off:** asymmetry off and carrier control Off → identical envelope to the stock build on the scope.
3. **Asymmetry:** at 150 %, positive peaks ×1.50 and negative peaks unchanged.
4. **Monitor Pre-PS:** with PS correcting, the monitor is clean, mono, with no click at TX→RX in AM.
5. **CW:** the sidetone is unchanged.
6. **IO Board:** CTRL+TUN, SHIFT+TUN, the hardware button, `ZZTT1;` / `ZZTT;` / `ZZTY1;`.

Tip for PureSignal in AM: calibrate in 2TONE at the same power, then switch to AM (or use *Relax Tolerance*).

---

## 10. Known behaviours and limits

- **DCC:** the carrier only returns to full level at about 100 % audio. A sensitivity setting could be added.
- **Carrier control without asymmetry:** with AMC/DCC on and asymmetry off, the negative limit (`neg_limit`, 95 % by default) still applies. This is intentional: it protects against pinch-off when the carrier is reduced.
- **Low "thump" at RX/TX in AM monitor:** also present in stock Thetis (the carrier is DC in the I channel). A ~20–30 Hz high-pass on `out[2]` would remove it, but it has not been added.
- **Protocol 2:** the tap is taken before `xcfir` as well (CFIR is used in protocol 2 only), so the monitor does not include the CFIR compensation. Only protocol 1 (HL2) has been tested.
- **AM asymmetry headroom:** the envelope is clamped at full scale (1.0). The internal carrier level is `c = 0.5 × sqrt(AM Carrier Level / 100)`, so `c = 0.5` at the recommended setting (100 %). With `pos_peak = 1.5`, the positive side is scaled cleanly as long as the audio stays below about 67 % modulation (`0.5 + 0.5 × x × 1.5 ≤ 1`). Above that, the clamp clips the top of the positive peaks (positive modulation is then at most 100 %). Positive modulation above 100 % needs a lower carrier: `c ≤ 1 / (1 + P)`, for example `c = 0.4` (Carrier Level 64 %) for 150 % positive with 100 % negative.
- **AM asymmetry and PEP:** PEP / carrier power = `(1 + m+)²`, where `m+` is the actual positive modulation. Because of the clamp it can never exceed `(1 / c)²`: 4 × at Carrier Level 100 %, 6.25 × at 64 %.
