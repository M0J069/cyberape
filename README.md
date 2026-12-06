# CyberApe

> A pocket airwaves watchdog for the 2.8" ESP32 "Cheap Yellow Display"
> (ESP32-2432S028R) -- with a space-helmeted silverback who reacts to
> everything it finds.

CyberApe listens to 2.4 GHz WiFi and Bluetooth around you and tells you
what is watching, tracking or attacking nearby. It runs standalone on the bare
board: plug it into USB power and it starts scanning.

**CyberApe is a fork of [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD)**
by skizzophrenic and its contributors. All of the detection engine, the
signature research, the alert card, the log, the terminal mode and the mesh are
their work. CyberApe adds the gorilla, the space scene, the attack detectors
below, and trims the rest. The full upstream README, with every contributor's
credit, is kept in [docs/SQUACHWATCH-README.md](docs/SQUACHWATCH-README.md).

## What it detects

**Surveillance and trackers** (from SquachWatch): Flock Safety and other
plate-reader cameras, Axon body cams, camera glasses (Ray-Ban Meta, Spectacles),
Bluetooth card skimmers, AirTags, Samsung / Google / Tile trackers, Remote ID
drones (decoded, with operator location), Ring and other WiFi cameras, Raven
gunshot sensors, Flipper Zero / Pwnagotchi / WiFi Pineapple, smart speakers
(off by default) and your own watch-list of network names.

**Attacks -- verifiable only.** CyberApe alerts only on what the radio frames
themselves prove:

| Alert | What proves it |
|---|---|
| DEAUTH FLOOD | a burst of WiFi deauthentication frames (from SquachWatch) |
| EVIL TWIN | one network name from two radios that disagree about security (from SquachWatch) |
| TRACKER SPAM | a flood of fake AirTags / tags from throwaway addresses (from SquachWatch) |
| BLE SPAM | 20+ new addresses in 10 s carrying pairing-popup payloads (Apple, Samsung, Google Fast Pair, Windows Swift Pair) |
| BEACON FLOOD | 25+ new networks in 10 s piled on one channel, or one radio cycling network names |
| POSSIBLE JAMMING | after 5 min of steady traffic, WiFi **and** Bluetooth both collapse in the same second and stay down. Labelled *possible*: a power cut looks the same |

It is receive-only, with one exception: the optional ApeMesh messaging
between CyberApes (off until you turn TRANSMIT on). There are no over-the-air
updates; firmware goes on over USB.

## Limits, honestly

- 2.4 GHz only. The CYD's ESP32 cannot hear 5 GHz WiFi, cellular, GPS or
  433/915 MHz.
- Signature matches are graded HIGH / MED / LOW per signature; many camera
  prefixes belong to chip makers shared with ordinary gadgets.
- POSSIBLE JAMMING needs a busy enough spot to judge and five minutes of
  listening first; it cannot tell a jammer from a power cut.

## Build

PlatformIO, `env:cyd` (or `env:cyd-ili9341` for the older panel batch):

    pio run -e cyd -t upload

Host tests: `make -C test`. PC emulator: `make -C sim`, then
`./sim/squachsim clear out.png`.

## License

**GNU General Public License v3.0**, the same as SquachWatch-CYD. See
[LICENSE](LICENSE). If you sell or give away a CyberApe, the buyer is
entitled to this source code -- point them at this repository.
