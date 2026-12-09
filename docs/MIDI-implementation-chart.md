# Audrey III — MIDI Implementation Chart

Model: Audrey III · Date: 9 Dec 2026 · Version: 1.4

| Function | | Transmitted | Recognized | Remarks |
|---|---|:-:|:-:|---|
| **Basic Channel** | Default | X | 1–16 | All channels (factory) |
| | Changed | X | 1–16 | Set in Audrey Manager |
| **Mode** | Default | X | Mode 1 | Mode 3 when a channel is set |
| | Messages | X | X | |
| | Altered | ************ | | |
| **Note Number** | | X | 0–127 | |
| | True voice | ************ | 16–72 | Notes outside are held at 16 or 72 |
| **Velocity** | Note ON | X | X | 9nH v=0 is Note OFF |
| | Note OFF | X | X | |
| **After Touch** | Key's | X | O | Feedback of that note's voice |
| | Ch's | X | O | Feedback of all voices |
| **Pitch Bend** | | X | O | ±2 semitones (factory), 0–12 in Audrey Manager |
| **Control Change** | 3 | X | O | Pump (any value) |
| | 7 | X | O | Output level |
| | 12 | X | O | Echo repeats |
| | 13 | X | O | Echo time, free |
| | 14 | X | O | Echo time, synced: 6 divisions |
| | 20 | X | O | Tune, ±12 semitones |
| | 21 | X | O | Tune in semitones, 64 = 0 |
| | 22 | X | O | Input level |
| | 23 | X | O | Input ducking off / on |
| | 24 | X | O | Pump amount |
| | 25 | X | O | Pump length |
| | 26 | X | O | Pump interval: 1/4, 1/2, 1 bar |
| | 70 | X | O | Body |
| | 71 | X | O | Feedback |
| | 72 | X | O | Decay |
| | 74 | X | O | Low pass |
| | 81 | X | O | High pass |
| | 85 | X | O | Body tracking off / on |
| | 86 | X | O | Drone off / on |
| | 87 | X | O | Auto pump off / on |
| | 88 | X | O | Mode 1, 2, 3 |
| | 90 | X | O | Reverb decay |
| | 91 | X | O | Reverb send |
| | 92 | X | O | Echo send |
| | 120 | X | O | All Sound Off |
| **Program Change** | | X | X | |
| | True # | ************ | | |
| **System Exclusive** | | O | O | USB only, for Audrey Manager |
| **System Common** | Song Pos | X | X | |
| | Song Sel | X | X | |
| | Tune | X | X | |
| **System Real Time** | Clock | X | O | When clock sync is on (factory on) |
| | Commands | X | O | Start only; Stop and Continue are ignored |
| **Aux Messages** | Local ON/OFF | X | X | |
| | All Notes OFF | X | O | CC 123 |
| | Active Sense | X | X | |
| | Reset | X | X | |

## Notes

1. **Ports.** MIDI in, and USB MIDI (device name "Audrey III"). Both are read at once, on the
   same channel. Audrey transmits nothing on its MIDI out; the only message it sends is the
   SysEx reply to Audrey Manager over USB. While Audrey Manager is connected, USB MIDI pauses
   and MIDI in keeps working.
2. **Notes.** Audrey has 3 voices. MIDI notes play their own pitch: the scale and the octave
   plates apply only to the plates. Velocity doesn't change the sound.
3. **Aftertouch** raises the feedback from where the knob and plate pressure leave it, up
   to full: channel pressure for every voice, poly aftertouch for the note's own voice
   only. A voice follows whichever of the two is higher. Neither has any effect until its
   first message arrives, and a voice's poly aftertouch starts from nothing on each new
   note. The pressure sensitivity (Tap + Note 2 Pad) applies to both, as to the plates:
   on low a full press lifts the feedback 60% of the way, on mid all the way, on high
   all the way from about 70% pressure.
4. **Control change values.**
   - Knobs (7, 12, 13, 20, 22, 24, 25, 70, 71, 72, 74, 81, 90, 91, 92): 0–127 is the knob's full travel. The
     last move wins, CC or knob. A knob with a second job on Tap (pump, reverb, input) or the
     body knob takes over again only once it's turned past the CC's value.
   - Off / on (23, 85, 86, 87): 0–63 off, 64–127 on.
   - Choices: 0–127 split into equal zones. CC 26: 0–42 1/4, 43–85 1/2, 86–127 1 bar.
     CC 88: 0–42, 43–85, 86–127. CC 14:
     0–21 1/16, 22–42 1/8, 43–63 dotted 1/8, 64–85 1/4, 86–106 dotted 1/4, 107–127 1/2,
     following the tempo. CC 88 picks the last mode when the one asked for isn't set up.
   - CC 21: each semitone is about 5 values wide; 64 is no transposition.
   - CC 3, 120 and 123: any value.
5. **CC 13** ends a synced echo time (CC 14) and the echo time follows the CC again.
6. **CC 120, All Sound Off:** turns the drone off and fades every voice out within 0.3 s.
   The echo tail fades out on its own.
7. **CC 123, All Notes Off:** held notes fade out with the decay; the drone keeps playing.
8. **Pitch bend** moves every note, on top of the tune knob. The range is set in Audrey
   Manager, for all modes: off, or 1 to 12 semitones up and down (factory 2). The wheel's
   ends reach exactly the range.
9. **Nothing is saved.** At power-up, and when the mode changes, Audrey goes back to the
   mode's stored settings (drone, body tracking, input ducking, pump interval and so on).
10. **Clock.** With clock sync on, Audrey follows MIDI clock for its tempo (pump, synced
   echo) and goes back to its own clock 150 ms after the last one. Start lines up the beat
   with the master. Clock sync and the MIDI channel are set in Audrey Manager.

| | | |
|---|---|---|
| Mode 1: OMNI ON, POLY | Mode 2: OMNI ON, MONO | O: Yes |
| Mode 3: OMNI OFF, POLY | Mode 4: OMNI OFF, MONO | X: No |
