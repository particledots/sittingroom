# Sitting Room

An original AU / VST3 audio effect for Logic Pro: nine delay chips in a row, one of them fed back to the front, from a small
clear room to total collapse. Inspired by the Nonlinearcircuits "I was Sitting in a Room", which is itself a tribute to Alvin
Lucier's "I am Sitting in a Room". It is not a copy, contains no Nonlinearcircuits artwork, and is not affiliated with
Nonlinearcircuits. The module is analogue electronics and delay chips; its published build guide and schematic were used only
to understand how it behaves.

In Logic: **Audio Units > particledots > Sitting Room** (an audio effect: put it in an Audio FX slot, mono, mono to stereo, or
stereo).

Status: **finished. 0.1.0 (milestone 1 of 1) tested in Logic on both Macs: works, sounds great** (reported 2026-12-29).

## Installing

Unzip the `SittingRoom-macOS` package and double-click `Install-Unofficial-Plugin.command` (it asks for your Mac password once
and installs the AU). `INSTALL.txt` in the package has the manual steps too. Universal binary (Apple Silicon and Intel), macOS
11 or newer, ad-hoc signed.

## What it does

```
track ─► In ─►(+)─► limiter ─► stage 1 ─► stage 2 ─► .. ─► stage 9
               ▲                  │          │                │
               │                  ├──────────┴─── each ───────┴─► Heard ─► Level ─► Pan ─► leveller ─┐
               └── Damp ◄─ Feedback ◄─ the chosen stage, or all nine                                  ├─► Mix ─► Out ─► limiter ─► out
track ──────────────────────────────────── dry ───────────────────────────────────────────────────────┘
```

| Control | What it does |
|---|---|
| In | How hard the track goes into the first chip (0 dB at about 2:00, +12 dB at full). |
| Stage 1 | The first stage's time, 30 ms to 3 s. With **Sync**, a note of Logic's tempo; one that does not fit falls back to the nearest that does. |
| Size | The time of each of the stages 2 to 9, 15 to 600 ms. Turn it while it plays: the pitch bends. With **Sync**, a note each. |
| Uneven | Sets the stages 2 to 9 apart from Size, always in the same pattern, so a small room sounds less like a rattle. At 0 they are all the same (and exactly on the beat with Sync). |
| Resonance, Tune | Four room tones. The sound passes them after every stage and on every trip round, so they build up and the rest is lost, as in Lucier's piece. Tune is the lowest tone, 60 to 600 Hz. At 0 the room tones are not there at all. |
| Feedback | How much goes back to the front. 100% loses nothing but what the chips and Damp dull; the module's own pot at full is 149%. |
| FEEDBACK FROM lamps | Which stage goes back: 1 to 9, or ALL. Even stages come back upright, odd ones upside down, so they sound different. |
| Damp | Takes the top off what goes back, 500 Hz to 16 kHz. |
| Keep going | **Off** (first load): every tail dies away, whatever the knobs say. **On**: it sounds without a track, also while Logic is stopped, until it is switched off. Feedback then sets how strong. |
| Breakdown | How badly the chips give up: the clock slips, stalls or falls in steps, scraps of memory stutter, bits get lost, and they hiss. The bigger the room, the more. Stage 1 suffers most. 0: only the chips' own grain. |
| Swell | Plus: the later the stage, the louder (more of the reverse illusion). Minus: the earlier the louder. |
| Width | How far the nine Pans really go. |
| Heard, Level, Pan (each stage) | The stage in the mix. A stage that is not heard still hands its sound on. 0 dB is the module's own level for that stage. |
| Moved by, Move | Moves stage 1's time from the LFO or the Follower (the track's loudness), up to 2 octaves each way. Plus: a louder track makes it longer, as positive CV does on the module. |
| Lag | How slowly stage 1's time settles: shorter quickly, longer four times slower, like the module's light sensor. |
| LFO | 0.01 to 20 Hz, or a length from 8 bars to 1/32 with Sync (locked to the bar while Logic plays). Seven shapes. The random ones repeat with the song when synced. |
| Follower | Gain and Speed of the loudness reading. |
| Mix | Dry and stages, both at full in the middle. 100%: only the stages, as the module. |
| Out | Output level. The last limiter is always on: untouched below -3 dB, never above -0.2 dB. |
| Zoom | Window size 75% to 200% (saved with the project). |

### The reverse illusion

The module makes its later stages louder than its earlier ones, so one hit becomes nine echoes that swell and then stop. It is an
illusion: nothing plays backwards. As on the module the swell is about 2 dB on a very short sound and up to about 6 dB on
longer ones. Swell makes more of it (preset *Backwards Room*).

### Never too loud

- Everything that goes back passes the limiter in front of stage 1.
- With Keep going off, the feedback may gain only while the track plays. From 1.5 seconds after the track goes silent less
  than everything comes back, and nothing after 34. Once only the chips' own noise is left, it fades out. Then the chips rest and
  use almost no CPU.
- With Keep going on, the loop holds its own level.
- A leveller holds long, loud sound from the stages at about -14 dB RMS. The last limiter cannot be switched off.

### Factory presets

In Logic's preset menu and on the panel, from a clear room to total collapse. They never change Zoom. All except Init are level
matched: averaged over pink noise, a drum loop and a bass line they come out as loud as the dry sound, within 1 dB (checked on
every build). Only the last two switch Keep going on.

Init, Small Clear Room, Tiled Hallway, Slap and Settle, Twenty-Seven Metres, Walking Away, Backwards Room, Odd One Out, Voices
in the Wall, Only the Room Is Left, Very Long Room, Nobody Home, Total Collapse.

## The panel

The gold "sections" look of the particledots plugins: colours, fonts and drawing helpers copied unchanged from Anamnesis
0.3.1's `Style.h` (through No More Waiting) under this plugin's own namespace. 1000 x 652 units at 100%.

- Each stage shows the sound inside its delay (newest on the left) and how long the delay really is at this moment, so a hit can
  be seen walking down the row.
- The gold lines are the true signal path: feedback only from the chosen stage and only while Feedback is up, only the stages
  that are heard lead to the mix, and Movement has a line to stage 1 only while something moves it.
- A control that does nothing at the moment is dimmed. Blue lamps are the only colour and mean "on" or "chosen".
- The fixed artwork is drawn once into a stored picture, and again only when something in it changes. 30 times a second only the
  live parts are redrawn. Nothing is drawn while the window is closed.

## From the module to the plugin

| Module | Plugin |
|---|---|
| IN | In |
| DELAY | Stage 1 |
| CV knob and jack | Move and Moved by |
| F/BACK knob | Feedback |
| F/BACK jack (stage 6 unless something is plugged in) | the FEEDBACK FROM lamps |
| outs 1 to 8 | each stage's Heard, Level and Pan |
| ALL | the nine together, Mix at 100% |
| the "Rd" resistors | Size |
| the "220k*" resistor | the long end of Stage 1, and Breakdown |

**Confirmed from the schematic** (page 4 of the build guide): the order; what each stage hands on and how loud each is heard;
every stage turning the sound upside down, and stage 9 entering ALL without its own amplifier; stage 6 as the usual feedback;
the feedback joining in front of stage 1, with 1.49 times the sound coming back at full; positive CV making stage 1 longer;
a 15.9 kHz low-pass before and after each chip, its second smoothing filter unused; no dry sound and no input level.

**Worked out, not confirmed**: that the chip itself does not turn the sound upside down (it fits the maker's remark that odd and
even stages sound different). How the module sounds could not be checked against a recording. The drawing does not show which
way DELAY turns.

**This version's choices, not the module's**: Size as a knob, and below about 40 ms; Uneven; Swell; Width, Level, Pan and Heard;
stage 9 and ALL as feedback sources with the levels of the nine sources made equal; Damp and the bass cut in the feedback
(without the cut it sinks into a rumble); Resonance and Tune; everything under Movement, and Lag's times; tempo sync; clockwise
Stage 1 being longer; Breakdown and what it does; In, Mix, Keep going, the limiters and the leveller. Left out: the small
treble filters and the protective diodes on the module's output jacks.

The nine stages work on left and right mixed together. The dry sound stays stereo.

Pitch Snap and the scales are not included: nothing here has a pitch to snap.

## Controls and codes

All 52 controls were fixed in 0.1.0 (ids, order, ranges, menus), so automation and saved projects never break. They are listed
in `check/golden/layout-0.1.0.txt`, which every build checks. Anything new is added at the end.

AU type `aufx`, plugin code `Sitr` (used by no other public particledots plugin), manufacturer `Pdot`, bundle id
`com.particledots.sittingroom`, internal name `SittingRoom`.

## Later (ideas, not built unless asked)

- A second row of nine chips, for true stereo.
- Movement for Size.
- A side chain for the Follower.
- Separate outputs to Logic for the nine stages.
- An effect loop: a filter or phaser in the feedback, as the maker suggests with patch cables.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

1. **Engine self-test** (`engine/tests`, plain C++; on Linux and on both kinds of Mac): every stage's time, level and polarity
   against the schematic, free and synced, at 44.1 to 192 kHz; the grain growing with the room; every feedback source, how
   strong, how late and which way up; the reverse illusion; the room tones, which never make anything louder; Mix 0 as the exact
   dry sound; tails from every source and for random settings, all ending in complete silence; Keep going from silence from every
   source and switched off again; two minutes of full-scale noise with everything at full; breakdowns and recovery; bounces
   identical sample for sample; the LFO, Follower and Lag; every switch and knob thrown without clicks; block sizes; random
   automation of everything at seven sample rates; bad numbers in the input; the first-load sound; the presets' levels. **CPU,
   with a hard limit for the heaviest setting at 48 kHz: under 15% of one core.**
2. **Plugin-layer check** (`check/`, `SittingRoomCheck`): the control list, saved projects, hosting like Logic, the real latency,
   two bounces, Logic's tempo and bar, the panel at five zoom sizes (the title in the drawn pixels, every text, every value and
   menu entry, no overlaps, dimming, the lamps, the flow lines in every state, a hit walking down the row, the stored artwork,
   the live areas, the drawing cost), the presets, heavy automation, and every read-out (no number with more than 2 decimals or
   4 digits). It also draws the `panel-pictures` download.
3. **macOS build** on an Intel Mac: AU and VST3, universal, ad-hoc signed, packed with the shared installer and INSTALL.txt; the
   engine test, Apple's **auval** and **pluginval** (strictness 5, AU and VST3) as Intel code.
4. **Apple Silicon check**: the same package unpacked on an Apple Silicon Mac; the engine test, auval and pluginval again. Any
   failure makes the run red. The package goes into the private draft release only when everything has passed.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel), `check/`,
`tools/install/` (the shared installer, unchanged).

## Reused code (all from particledots repos)

- **No More Waiting** (the starting point, itself built on **Disperson Delayed**): the one-bit chip and its breakdowns, tails that
  end, the leveller, the slow-light movement, the follower, the preset system with level matching, the panel's drawing in two
  layers, the check program, the workflow. Through them: the repo layout, installer, `Style.h` and fonts of **Anamnesis**; the
  oversampling, LFO shapes, tempo lengths, knobs and menus of **MODUQUAD**; the loop limiter of **Mimic-Phon**; the auval and
  pluginval gates of **Fourarea**. No More Waiting had not been tested in Logic when this was written, so everything taken from it
  is checked again here.
- **New**: the row of nine with the schematic's levels and polarity, the chip's inner loop (exact between clock ticks, so short
  delays are cleaner than long ones), the choice of feedback stage, the loop that holds its own level, chips that rest in
  silence, Uneven, Swell, Damp, the room tones, the feedback lamps, the presets and the panel layout.

Fonts: Space Grotesk and Marcellus (SIL Open Font License, licences in `plugin/Fonts/`), both built into the plugin.

## Test results

**Milestone 1 (0.1.0)**: tested in Logic by Bryn on both Macs (M4 Mac mini and Intel Mac), reported 2026-12-29: "tested sounds great".
