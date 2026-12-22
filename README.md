# BentoLab

Six plugins by **Octobird** for the 1010music Bento. The [Plugins](Plugins/Octobird) folder contains one build per plugin.

| Plugin | Version | Type | What it does |
|---|---|---|---|
| [Monomaker](AudioFX/README.md#monomaker) | 1.0.0 | Track insert | Routes stereo inputs independently or sends a mono mix to both outputs. |
| [Juno Chorus](AudioFX/README.md#juno-chorus) | 1.1.0 | Track insert | Adds stereo movement with two modulated delay lines. |
| [Cassette](AudioFX/README.md#cassette) | 1.1.1 | Track insert | Simulates tape speed drift, saturation and wear. |
| [Euclidean Gate](AudioFX/README.md#euclidean-gate) | 1.0.0 | Track insert | Gates audio in sync with the song. |
| [Euclidean Counter](MIDI-FX/Counter/User-Guide.txt) | 2.0.0 | MIDI FX | Advances through up to 16 pitch offsets on rhythmic hits. |
| [Euclidean LFO](MIDI-FX/LFO/User-Guide.txt) | 1.1.0 | MIDI FX | Samples an LFO on each hit to generate pitches. |

## Installation

1. Back up your projects and microSD card. Download [BentoLab-Plugins-v1.0.0.zip](https://github.com/octobird808/BentoLab/releases/download/v1.0.0/BentoLab-Plugins-v1.0.0.zip) and extract it.
2. If upgrading, move the old Octobird folders `counter2` and `lfo` off the card to avoid duplicate IDs. Their new names are `euclidean_counter` and `euclidean_lfo`. Merge the contents of `Plugins/Octobird` into `/Plugins/Octobird/` on the card. Keep existing unrelated plugins. For example, Cassette should be at `/Plugins/Octobird/cassette/plugin.elf`.
3. Restart Bento. Select audio inserts in **Mixer → Track FX** or choose a MIDI processor under **MIDI FX → Arpeggiator**. Each track supports one MIDI FX.
4. Check the project's **Plugins** page for load errors and CPU usage before saving.

## Compatibility and testing

Audio inserts use SDK 1.0.0 (ABI 1.0). MIDI FX use SDK 1.3.0 (ABI 1.3) and target firmware 1.7.7 Beta. Check firmware support before installation. Hardware validation is incomplete for Monomaker, both MIDI processors, Euclidean Gate, Juno Chorus in Manual mode and the CPU load of Cassette.

## Development

Use the matching 1010music SDK and Arm GNU toolchain. Audio sources are in [AudioFX/Source](AudioFX/Source). Each MIDI guide includes build and test commands for its adjacent Source folder. Preserve plugin IDs and parameter keys to keep saved projects compatible. Use Octobird as the creator and English for documentation and user-facing text.
