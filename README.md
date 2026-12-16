> [!IMPORTANT]
> **This repository has moved to [OpenHPSDR-Thetis-HL2-Mods](https://github.com/Aleziss/OpenHPSDR-Thetis-HL2-Mods).**
> All the features below (AM, SAS / ISB, monitor, HL2 IO Board / ATU) are now there, together with the RAC (Canada) HF band plan. New versions will only be published there. This repository is kept for reference.

# Thetis AM — VA2CST edition

A modified build of **OpenHPSDR Thetis** (MI0BOT fork, for the Hermes-Lite 2) with extra **AM transmit features**, **stereo AM / DSB receive (SAS, ISB)**, an improved **TX monitor**, and **HL2 IO Board / ATU** improvements.

> Based on Thetis MI0BOT **2.10.3.15** (HL2, protocol 1).
> Every change in the source is wrapped in `// VA2CST - ... - begin` / `// VA2CST - ... - end` comments, so it is easy to find, review, or remove.

**Design rule:** nothing here changes the normal behaviour of Thetis unless you turn the new option on. The signal sent to the HL2 is never modified by the monitor features, and PureSignal keeps working as before.

---

## Contents

- [The AM/SAM/DSB setup page](#the-amsamdsb-setup-page)
- [AM transmit features](#am-transmit-features)
  - [AM Transmit Asymmetry](#am-transmit-asymmetry)
  - [AM Transmit Carrier Control (AMC / DCC)](#am-transmit-carrier-control-amc--dcc)
- [Receive: SAS, ISB and independent filters](#receive-sas-isb-and-independent-filters)
  - [SAS — synchronous AM stereo](#sas--synchronous-am-stereo)
  - [ISB — independent sideband (DSB without wobble)](#isb--independent-sideband-dsb-without-wobble)
  - [Independent filters (SAM/DSB)](#independent-filters-samdsb)
- [TX monitor improvements](#tx-monitor-improvements)
- [HL2 IO Board / ATU](#hl2-io-board--atu)
- [Roadmap](#roadmap)
- [Installation](#installation)
- [For developers](#for-developers)
- [Operating notes](#operating-notes)
- [Credits and license](#credits-and-license)

---

## The AM/SAM/DSB setup page

Most new options are in **Setup → DSP → AM/SAM/DSB** (the tab was called "AM/SAM" in stock Thetis). Right-click on the **AM**, **SAM** or **DSB** mode button opens this page directly.

- **Receive** settings are in the **RX1** and **RX2 - AM / SAM / DSB Demodulation** groups (one set per receiver).
- **Transmit** settings are in the three **AM Transmit …** groups.

![AM/SAM/DSB setup page](docs/images/setup-dsp-am-sam.png)

---

## AM transmit features

### AM Transmit Asymmetry

Group **"AM Transmit Asymmetry"**

Lets the positive modulation peaks go above 100 % while the negative peaks stay limited, as broadcast and vintage AM transmitters often do. This gives a louder, fuller AM signal without over-modulating on the negative side (no carrier pinch-off, no splatter from it).

| Setting | Range | Default | What it does |
|---|---|---|---|
| Enable | on / off | off | Turns the feature on |
| Positive peak | 100 – 300 % | 150 % | Maximum positive modulation |
| Negative limit | 50 – 100 % | 95 % | Maximum negative modulation |

Verified on an oscilloscope, probe directly on the dummy load, 1 kHz tone: the negative side stayed at 3.6 V and the positive side went from 4.4 V to 6.6 V, exactly ×1.50 at the 150 % setting (both measured from the carrier level).

The pictures below were taken in a separate test at a lower tone level (1 V/div, 200 µs/div). They show the same behaviour: same troughs, higher positive peaks.

![Asymmetric AM on the scope](docs/images/scope-am-asymmetry.png)

> **Headroom:** keep the AM Carrier Level (Setup → Transmit → AM) at **100 %**, as in normal AM. The positive peaks are multiplied by *Positive peak* as long as the audio stays below about **65 % modulation**. Above that, a safety limit clips the top of the peaks at full scale (no splatter from going over, but the peaks become flat). If you want positive peaks above 100 % modulation, lower the Carrier Level (for example about 64 % for 150 % positive with 100 % negative).
>
> ⚠️ **PEP:** PEP = (1 + positive modulation)² × carrier power. At Carrier Level 100 % the safety limit keeps it at **4 × the carrier power** or less. With an external amplifier, set the carrier to about **¼ of its linear PEP rating** or less: flat-topped peaks on the scope mean something in the chain is saturating.

### AM Transmit Carrier Control (AMC / DCC)

Group **"AM Transmit Carrier Control"**

Changes the carrier level according to the audio level.

- **AMC (AM Companding):** reduces the carrier during loud audio, for more talk power at the same PEP.
- **DCC (Dynamic Carrier Control):** reduces the carrier during pauses and low audio, to save power and reduce amplifier heating.

| Setting | Range | Default |
|---|---|---|
| Mode | Off / AMC / DCC | Off |
| Depth | 1 – 6 dB | 3 dB |
| Attack | 1 – 100 ms | 5 ms |
| Release | 20 – 2000 ms | 300 ms |

AMC and DCC can be combined with the asymmetry. Note: in DCC mode, the carrier only returns to full level at about 100 % audio. A sensitivity setting may be added later.

---

## Receive: SAS, ISB and independent filters

The **Sideband Select (SAM/DSB)** group of each receiver has a new **Stereo** choice. The same choice applies to SAM and DSB:

| Sideband Select | SAM | DSB |
|---|---|---|
| LSB+USB | Normal SAM (stock) | Normal DSB (stock) |
| LSB | Lower sideband only (stock) | **New:** lower sideband only, no wobble |
| USB | Upper sideband only (stock) | **New:** upper sideband only, no wobble |
| **Stereo** | **SAS:** LSB left, USB right | **ISB:** LSB left, USB right, no wobble |

When Stereo is selected, the mode buttons show it: **SAM** becomes **SAS** and **DSB** becomes **ISB**. The mode itself is unchanged, so CAT, memories and filters work as before.

### SAS — synchronous AM stereo

SAM with the lower sideband in the left ear and the upper sideband in the right ear. The name comes from the KiwiSDR, which has the same mode.

- Your ears do part of the work: when selective fading or interference hits one sideband, you still hear the other one clearly.
- On an AM broadcast station, the programme sits in the centre (both sidebands carry it) and the noise is spread left and right.
- The fade leveler works on each side.

### ISB — independent sideband (DSB without wobble)

Each sideband is demodulated on its own, like SSB: LSB in the left ear, USB in the right ear. No carrier is needed.

**Why:** stock DSB keeps only the I channel, without phase recovery. If the other station is a few Hz off frequency, the phase between the two sidebands rotates, and they add up and cancel out in turn: the audio "wobbles". Separated, each sideband is demodulated like SSB, and a small offset only gives a slight change of pitch (a little higher on one side, a little lower on the other).

- With an offset, the sound image turns slowly from one ear to the other (a binaural beat at 2 × the offset). This is a tuning aid: one turn per second is about 0.5 Hz off.
- **LSB** or **USB** alone in DSB also removes the wobble (one sideband only, mono).
- For a station **with a carrier**, SAS is better: its PLL locks on the carrier.

*About the name:* ISB (Independent Sideband) is the term used on professional receivers (Racal, Watkins-Johnson) for "each sideband to its own output". Strictly speaking, ISB is a transmission with two different programmes on the two sidebands; on the receive side, "ISB mode" means demodulating the two sidebands separately.

### Noise reduction in stereo

NR, NR2, NR3, NR4, ANF and SNB process only one audio channel. While any of them is on, SAS and ISB automatically switch to **mono** (normal SAM, or LSB+USB), so the noise reduction still gets both sidebands. Stereo comes back as soon as they are turned off. The noise blankers (NB, NB2) work before the demodulator and stay in stereo.

### Independent filters (SAM/DSB)

Checkbox **"Independent filters (SAM/DSB)"**, one per receiver (default: off).

Stock Thetis already lets you move the two filter edges separately in AM, SAM and DSB, but only with **SHIFT + drag** on the panadapter. With this option checked, in **SAM and DSB** each edge moves on its own **without SHIFT**, and SHIFT + drag keeps the filter symmetric. Other modes are not changed.

Useful to cut an interfering station on one side only, or to make one sideband narrower than the other in SAS / ISB.

> Note: in **AM** (envelope detector), an asymmetric filter can add distortion. Use SAM for that.

---

## TX monitor improvements

Both options are in **Setup → Transmit → Monitor**. Right-clicking the **MON** button on the main window opens this page.

![Monitor group](docs/images/setup-transmit-monitor.png)

### Mono monitor (I only)

Checkbox **"Mono (I only)"** (default: on)

The TX monitor plays the I channel in both ears, in every mode. Before, the monitor was I in one ear and Q in the other, which sounds strange in headphones. Only the monitor buffer is changed; the TX signal is not touched.

### Pre-PureSignal monitor

Checkbox **"Pre-PS"** (default: on)

With PureSignal active, the normal monitor plays the **predistorted** signal, which sounds rough or crackly. With this option, the monitor listens to the signal **before** the PureSignal correction, so you hear clean audio, while the HL2 still receives the corrected signal.

- Same latency and same TX→RX ramp as the original monitor, so no added click.
- Off in CW (CW sidetone is unchanged).

---

## HL2 IO Board / ATU

These changes are also included in this build.

- **Longer ATU timeout:** raised from about 20 s to about **35 s**, longer than the IO Board firmware's own 30 s timeout. Slow tuners (for example the LDG AT-1000 Pro II) are no longer cut off.
- **SHIFT+TUN = tuner reset / bypass:** sends the reset/bypass command through the IO Board (AH-4: pass-through, LDG: toggles bypass). No RF is sent.
- **Hardware TUNE button:** a button on the KEY line (In2) starts an auto tune, like CTRL+TUN. Needs an external pull-up on KEY. No IO Board firmware change is needed.
- **CAT commands:**

  | Command | Action |
  |---|---|
  | `ZZTT1;` | Start an auto tune (same as CTRL+TUN) |
  | `ZZTT0;` | Stop the auto tune |
  | `ZZTT;` | Read: `1` while tuning, `0` otherwise |
  | `ZZTY1;` | Tuner reset/bypass (same as SHIFT+TUN) |

- **MIDI commands:** *HL2 Auto Tune* and *HL2 Tuner Reset/Bypass* (buttons, in the Midi2Cat command list).

Companion IO Board firmware (LDG AT-1000 Pro II tuner with amplifier sequencer and interlock):
[Aleziss/HL2IOBoard-LDG-AT1000-ProII](https://github.com/Aleziss/HL2IOBoard-LDG-AT1000-ProII)

---

## Roadmap

- [x] AM Transmit Asymmetry
- [x] AM Transmit Carrier Control (AMC / DCC)
- [x] Mono monitor
- [x] Pre-PureSignal monitor
- [x] SAS (synchronous AM stereo)
- [x] ISB / single-sideband DSB receive (no wobble)
- [x] Independent sideband filters in SAM and DSB
- [ ] Noise reduction on both channels in SAS / ISB
- [ ] Coherent DSB (Costas loop): mono DSB without wobble and without the binaural rotation
- [ ] DCC sensitivity setting

---

## Installation

This build replaces **five files** in an existing installation of Thetis MI0BOT **2.10.3.15**. There is no installer.

1. Close Thetis and back up your Thetis database.
2. In your Thetis program folder, rename the five original files:
   - `Thetis.exe` → `Thetis.exe.org`
   - `wdsp.dll` → `wdsp.dll.org`
   - `ChannelMaster.dll` → `ChannelMaster.dll.org`
   - `Midi2Cat.dll` → `Midi2Cat.dll.org`
   - `CATStructs.xml` → `CATStructs.xml.org`
3. Copy the five files from the [Releases](../../releases) zip into the same folder.
4. Start Thetis. The new options are off by default (except the two monitor options).

⚠️ **Replace the files together.** Replacing only `Thetis.exe` will not work: the new options call functions that only exist in the new `wdsp.dll` and `ChannelMaster.dll`. `Midi2Cat.dll` and `CATStructs.xml` add the MIDI and CAT tuner commands.

To go back to the original version, delete the new files and remove `.org` from the originals.

<!-- VA2CST: confirm whether the database can be shared with the stock version -->

## For developers

- [DEVELOPERS.md](DEVELOPERS.md) explains how and why the code was changed.
- [`patches/`](patches/) has the exact differences from stock 2.10.3.15, ready for `git apply`.
- The modified source files are in [`Project Files/Source`](Project%20Files/Source). Every change is marked with `VA2CST` comments.

Building: same as upstream Thetis. Open `Project Files/Source/Thetis_VS2026.sln` and build **Release / x64**. Built and tested with **Visual Studio 2026 Community** (version 18.13.0, December 2026 feature update).

To see all changes, search the source for `VA2CST`.

---

## Operating notes

- **PureSignal in AM:** calibrate in 2TONE at the same power, then switch to AM (or use *Relax Tolerance*).
- **Checking PureSignal after changes:** "Correcting" status, feedback about 146, AmpView unchanged.
- **Monitor latency:** can be reduced in Setup → DSP → Options (Low Latency filter type, filter size, TX buffer size) and in the ASIO buffer settings.
- A low "thump" can be heard in the monitor at RX/TX transitions in AM. This also exists in stock Thetis (the carrier is DC in the I channel).
- **Reading the RF envelope on a scope:** an AM signal looks like a mirror image above and below the centre line; look at the top half only. Flat tops mean saturation somewhere in the chain. An envelope that changes shape with the trigger level is a sampling effect of the scope (use Peak Detect if available).

---

## Credits and license

- **Thetis** — Richard Samphire MW0LGE and contributors
- **HL2 fork** — Reid Campbell MI0BOT
- **WDSP** — Warren Pratt NR0V
- Original **PowerSDR** — FlexRadio Systems
- AM, receive and monitor changes — **Claude Perreault, VA2CST / VA2HZ**

This project is distributed under the same license as Thetis (GNU GPL). See [LICENSE](LICENSE).

This is an experimental, unofficial build. Use at your own risk, and always check your transmitted signal.
