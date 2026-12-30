# Changelog

## 0.1.0 — milestone 1 of 1, finished (tested in Logic on both Macs, reported 2026-12-29: works, sounds great)

- First build. AU (`aufx` / `Sitr` / `Pdot`) and VST3, universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc
  signed. In Logic: Audio Units > particledots > Sitting Room.
- Nine delay chips in a row, each with Heard, Level and Pan. Order, levels, polarity and tone filters follow the module's
  schematic.
- Stage 1: 30 ms to 3 s. Size: 15 to 600 ms for each of the stages 2 to 9, turned while it plays. Both free or in Logic's
  tempo. Uneven sets the stages apart.
- Feedback from any stage or from all nine, 0 to 150%, with Damp.
- Movement of stage 1: an LFO with tempo sync, or a follower, through a slow-light Lag.
- Swell (more, or less, of the reverse illusion) and Width.
- Breakdown: slips, stalls, zippers, stutters, lost bits and hiss, more in bigger rooms.
- Resonance and Tune: four room tones that build up with every stage and every trip round. 0 on first load.
- Keep going (off on first load). Off: every tail ends in complete silence. On: it sounds without a track.
- A better chip loop than No More Waiting's: short delays are now cleaner than long ones, as on the real chip.
- A limiter in the feedback, a leveller, and an always-on output limiter.
- Bounces with the same settings are identical, sample for sample.
- 13 presets, level matched.
- The complete control list (52 controls), stored in `check/golden/layout-0.1.0.txt`.
- The panel as approved (draft 1 with the room resonance, 2026-12-27), 1000 x 652 units, Zoom 75% to 200%.
