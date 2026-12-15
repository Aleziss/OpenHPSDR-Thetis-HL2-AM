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
7. [Receive: SAS, ISB and independent filters](#7-receive-sas-isb-and-independent-filters)
8. [UI and settings plumbing](#8-ui-and-settings-plumbing)
9. [New exported functions](#9-new-exported-functions)
10. [Test procedure](#10-test-procedure)
11. [Known behaviours and limits](#11-known-behaviours-and-limits)

---

## 1. Patch files

| File | From → to | Content |
|---|---|---|
| `patches/1-hl2-io-board.patch` | stock 2.10.3.15 → IO Board version | ATU timeout, SHIFT+TUN bypass, hardware TUNE button, CAT and MIDI commands |
| `patches/2-am-monitor-and-receive.patch` | IO Board version → AM version | AM asymmetry, AMC/DCC, mono monitor, pre-PS monitor, MON right-click, SAS, ISB, independent sideband filters |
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
| `Thetis.exe` | `Console/console.cs`, `console.Designer.cs`, `setup.cs`, `setup.designer.cs`, `radio.cs`, `dsp.cs`, `cmaster.cs`, `Midi2CatCommands.cs`, `CAT/CATCommands.cs`, `CAT/CATParser.cs` |
| `CATStructs.xml` | `Console/CAT/CATStructs.xml` (copied next to `Thetis.exe` by the build; defines `ZZTT` / `ZZTY`) |
| `Midi2Cat.dll` | `Midi2Cat/Midi2Cat.Data/CatCmdDb.cs` (MIDI command list: *HL2 Auto Tune*, *HL2 Tuner Reset/Bypass*) |
| `wdsp.dll` | `wdsp/ammod.c`, `ammod.h`, `TXA.c`, `main.c`, `iobuffs.c`, `amd.c`, `amd.h`, `RXA.c`, `patchpanel.c`, `patchpanel.h` |
| `ChannelMaster.dll` | `ChannelMaster/cmaster.c`, `cmaster.h`, `sidetone.h` |

The binaries must be replaced **together**. The new `Thetis.exe` imports functions that do not exist in the stock DLLs, so a mixed set will fail when the setting is applied.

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

MIDI: `HL2AutoTune` and `HL2TunerResetBypass` in `Midi2CatCommands.cs` (any press triggers, release is ignored), declared as button commands 802 and 803 in `Midi2Cat/Midi2Cat.Data/CatCmdDb.cs` so they appear in the Midi2Cat command list.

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

## 7. Receive: SAS, ISB and independent filters

Files: `wdsp/amd.c`, `amd.h`, `RXA.c`, `patchpanel.c`, `patchpanel.h`; `Console/console.cs`, `setup.cs`, `setup.designer.cs`, `radio.cs`, `dsp.cs`.

### Design choices

- **No new mode.** SAM stays SAM and DSB stays DSB, so CAT, memories, band stacks and filter presets are untouched. Stereo is a 4th choice in the existing **Sideband Select** group, which now applies to SAM and DSB.
- **Per receiver.** RX1 and RX2 have their own Stereo choice and Independent filters checkbox.
- **Stock path untouched.** With Sideband Select on LSB+USB, SAM and DSB run exactly the stock code. In DSB the demodulator is not even running in that case.

### Sideband separation in `amd.c`

The stock SAM demodulator (mode 1) already computes the two sidebands separately (the `ai_ps`, `bi_ps`, `aq_ps`, `bq_ps` terms), but only when `sbmode != 0`, to output LSB or USB alone. The change:

- The separation also runs when `stereo` is set.
- In stereo, `LSB → I` (left) and `USB → Q` (right) are written to the output buffer, instead of the same mono value on both channels:

  ```
  audioL = (ai_ps - bi_ps) + (aq_ps + bq_ps)   // LSB
  audioR = (ai_ps + bi_ps) - (aq_ps - bq_ps)   // USB
  ```

- The fade leveler runs on each side, with a second DC tracker `dc2` for the right channel and the common carrier reference.
- `sbmode` is set to 0 by the UI in stereo, so the PLL and the rest of the SAM work exactly as in normal SAM.

**DSB (mode 2, new):** the same separation, with a fixed oscillator (`vco = 1, 0`), no PLL and no fade leveler (there is no carrier). The demodulator runs in DSB only when Sideband Select is LSB, USB or Stereo (`RXAAMDDSBRun`). With LSB+USB, DSB is the stock path (I channel, no demodulator).

`RXAAMDDSBCheck` (called before the change, without `csDSP`) and `RXAAMDDSBSet` (after, with `csDSP`) start or stop the demodulator and update the `bp1` gain, in the same way as the stock `SetRXAAMDRun`.

### Why ISB has no wobble

Stock DSB keeps only the I channel, without phase recovery. With an offset of a few Hz, the phase between the two sidebands rotates; they add up and cancel out in turn ("wobble"). Each sideband demodulated on its own behaves like SSB: the offset only shifts the pitch slightly (up on one side, down on the other). Heard in stereo, this becomes a slow rotation of the image between the ears (binaural beat at 2 × offset), useful as a tuning aid.

### Keeping the stereo: `patchpanel.c` and `RXA.c`

- The RXA patch panel copies I into Q (`copy == 1`) to make the audio mono when binaural (BIN) is off. That copy would collapse LSB/USB back to mono, so `xpanel` skips it when `panel->amd_stereo` is set. With BIN on, nothing changes.
- `panel->amd_stereo` is recalculated **every block** in `xrxa`, just before `xpanel`: `amd running && mode >= 1 (SAM or DSB) && stereo && !nr_mono`. It is also updated by `RXAAMDStereoUpdatePanel()` when the mode, run state or stereo flag changes.
- `RXASetPassband`: `bp1` filters the **demodulated audio**. In AM/SAM it must stay symmetric, otherwise an asymmetric passband would distort the audio and mix left and right. So when the AM demodulator runs, `bp1` is set to `±max(|f_low|, |f_high|)`. The actual sideband selection (asymmetric edges) is done before the demodulator by `nbp0`, which keeps the real edges. Stock Thetis always sends symmetric edges in AM/SAM, so this changes nothing there.

### Noise reduction → mono

NR, NR2, NR3, NR4, ANF and SNB process a single channel and left the right channel empty. In `xrxa`, before `xamd`, `amd->nr_mono` is set if any of them is running. In that case `amd.c` outputs normal SAM (LSB+USB, mono), so the noise reducer gets both sidebands, and the panel stays mono. Checked every block: stereo returns as soon as they are turned off. The noise blankers act before the demodulator and are not affected.

Earlier attempts, abandoned: copying the left channel to the right (gave LSB only), and a 40 dB level test.

### Indicator and the button-text trap

`console.SetSAMStereoIndicator(rx, stereo)` changes the text of the mode buttons: **SAM → SAS** and **DSB → ISB**. Only the text changes; the mode is still SAM or DSB.

⚠️ **Trap:** Thetis picks the mode from the **text** of the mode button, in `radModeButton_CheckedChanged` and `radRX2ModeButton_CheckedChanged`. Without `case "SAS":` next to `case "SAM":` and `case "ISB":` next to `case "DSB":` in both switches, clicking the SAS or ISB button does nothing. Anyone renaming a mode button must update these switches.

### Independent filters

Stock Thetis already detaches the two filter edges with SHIFT + drag in two-sideband modes:

```
bMirrorSidebands = CurrentDSPhasTwoSidebands(rx) && !Common.ShiftKeyDown;
```

This line appears 4 times in the panadapter mouse handling of `console.cs`. It becomes:

```
bMirrorSidebands = CurrentDSPhasTwoSidebands(rx) && (Common.ShiftKeyDown == IndependentSidebandFiltersActive(rx));
```

`IndependentSidebandFiltersActive(rx)` is true only when the receiver's checkbox is on **and** the mode is SAM or DSB. So with the option off, or in any other mode (AM included), the behaviour is exactly stock. With it on, in SAM/DSB the edges are independent by default and SHIFT mirrors them.

---

## 8. UI and settings plumbing

The new settings follow the usual Thetis pattern:

`setup.designer.cs` (controls) → `setup.cs` (`_ValueChanged` / `_CheckedChanged` handlers, also called in the "force all" section at startup) → `radio.cs` (properties with `_dsp` shadow and `update` / `force` logic) → `dsp.cs` (`DllImport`) → `wdsp.dll`.

The monitor checkboxes call `cmaster.SetMonitorMono` / `SetMonitorPrePS` directly (`ChannelMaster.dll`).

| UI | Location | Default |
|---|---|---|
| AM Transmit Asymmetry (Enable, Positive peak %, Negative limit %) | Setup → DSP → AM/SAM/DSB | off, 150 %, 95 % |
| AM Transmit Carrier Control (Mode, Depth dB, Attack ms, Release ms) | Setup → DSP → AM/SAM/DSB | Off, 3, 5, 300 |
| Sideband Select (SAM/DSB): new **Stereo** choice (`radStereo`, `radRX2Stereo`) | Setup → DSP → AM/SAM/DSB, RX1 and RX2 groups | LSB+USB |
| Independent filters (SAM/DSB) (`chkIndepSBFilters`, `chkRX2IndepSBFilters`) | Same groups | off |
| Mono (I only), Pre-PS | Setup → Transmit → Monitor | both checked |
| Right-click on MON | Main window | opens Setup → Transmit |
| Right-click on DSB (RX1), AM / SAM / DSB (RX2) | Main window | opens Setup → DSP → AM/SAM/DSB (AM and SAM on RX1 already did in stock) |

Renamed texts: the tab "AM/SAM" → "AM/SAM/DSB"; the groups "RX1/RX2 - AM / SAM Demodulation" → "… AM / SAM / DSB Demodulation"; "Sideband Select (SAM ONLY)" → "Sideband Select (SAM/DSB)". "AM Transmit Carrier Control" follows the other two "AM Transmit …" groups.

The Stereo radio buttons set `RXAMDSBMode = 0` (both sidebands) and `RXAMDStereo = 1` on both sub-receivers of that receiver; any other choice sets `RXAMDStereo = 0`. `RXAMDStereo` in `radio.cs` follows the same `_dsp` shadow / copy / restore pattern as `RXAMDSBMode`.

The percentages are converted to ratios in `setup.cs` (150 % → 1.5). The settings are disabled (greyed out) when their feature is off.

---

## 9. New exported functions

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
| `SetRXAAMDStereo` | `int channel, int stereo` (0 off, 1 = LSB left / USB right, in SAM and DSB) |

Internal (not exported): `premon_to_r2`, `premon_gainbuf`, `premon_from_r2`, `RXAAMDStereoUpdatePanel`, `RXAAMDDSBRun`, `RXAAMDDSBCheck`, `RXAAMDDSBSet`.

### ChannelMaster.dll

| Function | Arguments |
|---|---|
| `SetMonitorMono` | `int xmtr_id, int mono` |
| `SetMonitorPrePS` | `int xmtr_id, int on` |

---

## 10. Test procedure

After any change in this area:

1. **PureSignal still works:** status "Correcting", feedback about 146, AmpView unchanged from before.
2. **Stock behaviour when off:** asymmetry off and carrier control Off → identical envelope to the stock build on the scope.
3. **Asymmetry:** at 150 %, positive peaks ×1.50 and negative peaks unchanged.
4. **Monitor Pre-PS:** with PS correcting, the monitor is clean, mono, with no click at TX→RX in AM.
5. **CW:** the sidetone is unchanged.
6. **IO Board:** CTRL+TUN, SHIFT+TUN, the hardware button, `ZZTT1;` / `ZZTT;` / `ZZTY1;`, the two MIDI commands.
7. **Receive, stock behaviour:** Sideband Select on LSB+USB and Independent filters off → AM, SAM and DSB sound and behave exactly as stock (DSB still wobbles on an off-frequency station: that is the stock behaviour).
8. **SAS:** the SAM button reads SAS, the PLL locks, LSB left and USB right; turning on NR / ANF / SNB gives mono, turning it off brings stereo back.
9. **ISB:** the DSB button reads ISB, no wobble; LSB / USB alone in DSB also without wobble; audio level similar to stock DSB.
10. **Mode buttons:** clicking the SAS / ISB buttons really changes the mode (see the button-text trap in section 7).
11. **Independent filters:** in SAM / DSB the edges move separately without SHIFT, SHIFT keeps the filter symmetric; other modes unchanged.

Tip for PureSignal in AM: calibrate in 2TONE at the same power, then switch to AM (or use *Relax Tolerance*).

---

## 11. Known behaviours and limits

- **DCC:** the carrier only returns to full level at about 100 % audio. A sensitivity setting could be added.
- **Carrier control without asymmetry:** with AMC/DCC on and asymmetry off, the negative limit (`neg_limit`, 95 % by default) still applies. This is intentional: it protects against pinch-off when the carrier is reduced.
- **Low "thump" at RX/TX in AM monitor:** also present in stock Thetis (the carrier is DC in the I channel). A ~20–30 Hz high-pass on `out[2]` would remove it, but it has not been added.
- **Protocol 2:** the tap is taken before `xcfir` as well (CFIR is used in protocol 2 only), so the monitor does not include the CFIR compensation. Only protocol 1 (HL2) has been tested.
- **SAS / ISB with noise reduction:** NR, NR2, NR3, NR4, ANF and SNB are single-channel, so the output falls back to mono while any of them is on. Running them on both channels would be possible but heavy (two instances, twice the CPU).
- **ISB rotation:** with a frequency offset the image rotates between the ears (binaural beat at 2 × offset). Removing it needs a coherent DSB demodulator (Costas loop), a possible future option in the same `amd.c` mode.
- **AM asymmetry headroom:** the envelope is clamped at full scale (1.0). The internal carrier level is `c = 0.5 × sqrt(AM Carrier Level / 100)`, so `c = 0.5` at the recommended setting (100 %). With `pos_peak = 1.5`, the positive side is scaled cleanly as long as the audio stays below about 67 % modulation (`0.5 + 0.5 × x × 1.5 ≤ 1`). Above that, the clamp clips the top of the positive peaks (positive modulation is then at most 100 %). Positive modulation above 100 % needs a lower carrier: `c ≤ 1 / (1 + P)`, for example `c = 0.4` (Carrier Level 64 %) for 150 % positive with 100 % negative.
- **AM asymmetry and PEP:** PEP / carrier power = `(1 + m+)²`, where `m+` is the actual positive modulation. Because of the clamp it can never exceed `(1 / c)²`: 4 × at Carrier Level 100 %, 6.25 × at 64 %.
