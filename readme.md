# RaceLink WLED Usermod

A custom WLED usermod for **RaceLink wireless nodes**.

This repository contains the RaceLink-specific WLED usermod code as well as ready-to-use **build profiles** for supported hardware variants. It is intended for users who want to build WLED firmware with RaceLink support **without depending on a custom WLED fork**.

In a typical setup:

- **RaceLink_WLED** provides the wireless node firmware
- **RaceLink_Gateway** sends commands to those nodes, receives their responses, and bridges the wireless link to USB
- **RaceLink_Host** communicates with the gateway over USB and provides higher-level control logic, integrations, and web interfaces

This repository is focused on the **WLED-based node side** of the RaceLink ecosystem. It does **not** contain the gateway firmware and it does **not** contain the host-side application.

> **Status:** Testing.

---

## What this repository provides

- the **RaceLink WLED usermod**
- ready-to-use **PlatformIO build profiles** for supported hardware variants
- board-specific compile-time settings such as:
  - wireless modem selection
  - SPI pin definitions
  - LED pin and strip configuration
  - selected WLED feature flags
  - battery usermod configuration
  - optional e-paper display support

At the moment, the hardware-specific pin mappings are still defined in the build profiles. In a future revision, these settings may be moved into the WLED usermod configuration UI.

---

## Role in the RaceLink ecosystem

RaceLink_WLED provides the wireless node firmware layer of the RaceLink system:

```text
RaceLink_Host  <--USB-->  RaceLink_Gateway  <--wireless-->  RaceLink nodes
                                                           ├─ RaceLink_WLED nodes
                                                           ├─ Startblocks
                                                           └─ Custom nodes
```

Typical responsibilities of the WLED-based node firmware include:

- receiving RaceLink packets over the wireless link
- applying control and configuration commands on the node
- driving one or more LED outputs through WLED
- participating in synchronization flows
- reporting node responses and device-specific status back through the gateway to the host
- optionally supporting battery monitoring and e-paper display features on supported hardware

---

## Current project structure

The repository currently contains the RaceLink WLED usermod sources plus build-profile files for supported hardware variants:

```text
RaceLink_WLED/
├─ build_profiles/          board profiles, one per hardware variant
├─ data/                    rf_channels.json, the channel plan the nodes share
├─ docs/                    design notes for individual features
├─ scripts/                 release tooling (staging, versioning, WLED patching)
├─ tests/                   static tests for that tooling
├─ library.json             PlatformIO manifest for the usermod
├─ wled_source.json         the pinned WLED ref and upstream patches
├─ version.json             the RaceLink_WLED release version
├─ racelink_wled.h/.cpp     the usermod itself
├─ racelink_proto.h         the RaceLink wire protocol
├─ racelink_channel_label.h which channel number a node shows at boot
├─ racelink_transport_*.h   radio and Ethernet transports
├─ racelink_w5500_udp.h     W5500 UDP driver for the Ethernet node
├─ racelink_headless.h      headless-master mode
├─ racelink_deferred_restart.h  restart once the answer to the host is sent, or new settings are saved
├─ racelink_indicators.h    LED feedback patterns
├─ racelink_track_fx.h      soft overlays in a pilot's colour during a race
├─ racelink_fade.h          dimming of whole groups by the host
├─ racelink_power.h         what the radio chip may send, by board
├─ racelink_startblock.h    which display makes a node a start block
├─ racelink_epaper.h/.cpp   the e-paper displays of a start block
├─ *_nvs.h                  persisted LED and radio configuration
└─ readme.md
```

This layout combines the usermod source itself with the hardware-specific PlatformIO override profiles required to build supported RaceLink node variants.

---

## Supported hardware profiles

Five profiles are built and published by every release:

- `RaceLink_Node_v1_c3_ct62.platformio_override.ini`
- `RaceLink_Node_v3_s2_llcc68.platformio_override.ini`
- `RaceLink_Node_v4_s3_llcc68.platformio_override.ini`
- `RaceLink_Node_v5_s3_eth.platformio_override.ini`
- `RaceLink_Node_v6_s3_heltec_wpaper.platformio_override.ini`

That list is `SHIPPING_PROFILE_FILENAMES` in `scripts/release_profiles.py`; a
profile that is not named there is not built, whatever else it is.

Two more files in the directory are not shipping profiles:

- `all_profiles.platformio_override.ini` — every environment in one file, for
  building several variants from a single checkout.
- `bak_RaceLink_Node_v3_s2_llcc68.platformio_override.ini` — a kept-around
  earlier revision of the v3 profile.

These profiles contain the required compile-time configuration for the currently supported RaceLink node hardware.

---

## Start blocks

A start block is a node with a display that shows the pilots of a heat. It is a
function of the normal firmware for the boards Rev3 and Rev4, not a build of its own:
connect one of the displays and name it in the device options of RaceLink Host, or on
the WLED settings page under **Usermods → RaceLink → Startblock Display**. The node
restarts and reports itself as a start block from then on. While the setting is
**off**, the display code does not run and takes no memory for a picture.

| Setting | Display |
|---|---|
| `e-paper 3.7"` | GDEY037T03, 240×416, controller UC8253 |
| `e-paper 2.9"` | DEPG0290BS, 128×296, controller SSD1680 |

The pins are in the build profile (`RACELINK_EPAPER_*`) and can be changed on the same
settings page. If they are in use for something else, the node stays a normal one, and the
info page of WLED says why.

Which display is connected the node cannot find out, it has to be set. After every start
the display shows "RaceLink Startblock", that is how you see that it works. After that it is
drawn only when the host sends something: e-paper keeps its picture without power.

The Heltec Wireless Paper has its display built in and is always a start block.

Up to version 1.0 the start block on the Rev3 board had a profile and a device type of its
own (`RaceLink_Node_v3_s2_llcc68_epaper`, type 50). Such a node gets the normal Rev3
firmware now, and stays a start block with the 3.7" display.

---

## Requirements

Before building, make sure you have:

- a local checkout of the official **WLED** repository
- **PlatformIO** installed  
  Either through **VS Code + PlatformIO extension** or a standalone PlatformIO installation
- a supported ESP32-based target board
- the matching RaceLink build profile for your hardware

---

## Quick start

### 1. Get the official WLED repository

Clone or download the official WLED repository, at the release this firmware is
built against (see **Which WLED version** below):

```bash
git clone --branch v16.1.0 https://github.com/wled/WLED.git
```

You can also fork it on GitHub first and then clone your fork.

### 2. Get this RaceLink repository

Clone or download this repository:

```bash
git clone https://github.com/PSi86/RaceLink_WLED.git
```

### 3. Select the matching build profile

Choose the `.platformio_override.ini` file that best matches your hardware from the `build_profiles` directory.

### 4. Copy it into the WLED root directory

Copy the selected profile into the root of your local WLED checkout and rename it to:

```text
platformio_override.ini
```

WLED loads this file automatically via its PlatformIO configuration.

### 5. Build the firmware

Run PlatformIO with the environment defined in the selected profile:

```bash
pio run -e <envname>
```

or build it directly from **VS Code / PlatformIO**.

---

## Example build commands

Depending on the selected profile, typical build commands may look like this:

```bash
pio run -e RaceLink_Node_v1_c3_ct62
pio run -e RaceLink_Node_v3_s2_llcc68
pio run -e RaceLink_Node_v4_s3_llcc68
```

---

## Build profile notes

The provided build profiles currently define hardware-specific values such as:

- modem type (`RACELINK_SX1262` or `RACELINK_LLCC68`)
- SPI pin mapping for the radio
- radio parameters such as frequency, bandwidth, spreading factor, and TX power
- LED data pins and bus configuration
- battery measurement settings
- optional e-paper display pin mapping

This means that users should **start with the closest matching profile** and then adjust it if their hardware differs.

---

## Which WLED version

`wled_source.json` names the WLED sources a RaceLink image is built from:

```json
{
  "ref": "v16.1.0",
  "patches": ["wled_patches/battery-um-data.patch"]
}
```

* `ref` — the wled/WLED tag to build against, or `"latest"` to resolve the
  newest published upstream release at build time.
* `patches` — patch files in this repository, applied on top of that tag, in
  order. `git apply` is strict here: a patch that no longer fits the tag fails
  the build rather than being fuzzed into place.
* `patch_prs` — numbers of upstream pull requests, applied before the files.
  Meant for a trial: a pull request is fetched as it is on the day of the build.

Both the compile-only build and the release read this file, so a pull request
is compiled against the same tree a release would ship. Both workflows still
take a `wled_ref` and a `wled_patch_prs` input for a one-off run; leaving them
empty uses the pinned values, and `latest` / `none` are the ways to ask for
something else explicitly. `none` leaves out the patch files, too.

Pinning is deliberate. Every build profile inherits its platform, toolchain and
NeoPixelBus version from WLED's shared `[esp32]`, `[esp32s2]`, `[esp32s3]` and
`[esp32c3]` sections. On WLED's `main` those sections have already moved from
ESP-IDF 4.4 to 5.5, so an unpinned build would adopt a new toolchain — and a
different OTA story — the day the next WLED release appears, with no commit
here to point at.

`battery-um-data.patch` lets the battery usermod export its readings through
`um_data`. Without it `getUMData(USERMOD_ID_BATTERY)` never succeeds and a node
reports no battery state; nothing fails, the lookup is simply retried forever.
It goes back to wled/WLED#5521, which is written against 16.0 and does not fit
16.1, where that usermod was rewritten. Two things are different from there:

* The voltage is exported as measured. WLED 16.1 calls a reading above
  `max-voltage` + 10 % invalid, and that limit is 4.2 V unless somebody changed
  it. A node with a 2S pack would report no voltage at all. WLED's own info page
  does show "invalid" for such a node until `max-voltage` is set to fit the pack.
* One reading is exported at boot. Before, a node reported 0 V for the first ten
  seconds.

To carry the patch to another WLED version, apply it by hand in a checkout of
that tag, then write `git diff -- usermods/Battery` back into the file, with LF
line endings.

---

## Using this repository as an external usermod source

The intended usage model is:

1. keep your local WLED checkout based on the **official WLED repository**
2. reference this repository through `custom_usermods`
3. keep all RaceLink-specific board settings inside `platformio_override.ini`

This avoids the need for a dedicated WLED fork just to build RaceLink-enabled firmware.

---

## Integration with other RaceLink repositories

This repository is usually used together with:

### RaceLink_Gateway

Contains the embedded firmware for the USB gateway that forwards wireless traffic between the host and RaceLink-compatible nodes.

Repository:  
`https://github.com/PSi86/RaceLink_Gateway`

### RaceLink_Host

Contains the host-side software that communicates with the gateway over USB and typically runs the higher-level control logic, integrations, and web interfaces.

Repository:  
`https://github.com/PSi86/RaceLink_Host`

### Official WLED

Provides the underlying WLED codebase that this repository extends through its usermod and build-profile workflow.

Repository:  
`https://github.com/wled/WLED`

---

## Typical system setup

A common deployment looks like this:

1. **RaceLink_WLED** firmware runs on wireless nodes
2. **RaceLink_Gateway** firmware runs on the USB-connected gateway hardware
3. **RaceLink_Host** runs on a Raspberry Pi, PC, or similar host system
4. The host communicates with the gateway over USB
5. The gateway exchanges wireless packets with the RaceLink nodes
6. Users interact with the system through the host integration and web interface layers

---

## Customizing for your own hardware

If your hardware differs from the provided profiles, you will most likely need to adjust:

- radio SPI pins
- modem type
- LED pin definitions
- button pin
- battery measurement pin and scaling
- optional e-paper pins
- selected WLED feature flags

For derived hardware, it is usually easiest to duplicate the closest matching profile and modify only the necessary values.

---

## Troubleshooting

### Build fails because the environment name does not exist

Make sure the environment name passed to `pio run -e ...` matches the `[env:...]` section inside the selected profile.

### Usermod is not found

Verify that the selected profile contains the correct `custom_usermods` entry and that the referenced repository or local path is available.

### Wrong pin mapping or non-working radio

Check the `RACELINK_PIN_*` definitions and modem selection in the chosen build profile.

### Wrong battery reading

Review the battery measurement pin and voltage multiplier settings in the profile.

### The firmware builds but does not behave as expected in the RaceLink system

Check that the node build profile matches the actual hardware and that the gateway and host components in the rest of the system are using compatible settings and firmware versions.

---

## Intended audience

This repository is mainly intended for:

- RaceLink node firmware builds
- custom WLED-based RaceLink hardware
- development and testing of RaceLink-compatible wireless nodes
- developers building complete RaceLink systems from host to gateway to node

---

## Related repositories

- RaceLink WLED nodes: `https://github.com/PSi86/RaceLink_WLED`
- RaceLink Gateway: `https://github.com/PSi86/RaceLink_Gateway`
- RaceLink Host: `https://github.com/PSi86/RaceLink_Host`
- Official WLED repository: `https://github.com/wled/WLED`

---

## Notes

This repository provides the **WLED-based wireless node layer** of the RaceLink project.

It does not replace the official WLED repository, but extends it with RaceLink-specific functionality and hardware profiles so that RaceLink-compatible wireless nodes can be built and integrated into the larger RaceLink system.
