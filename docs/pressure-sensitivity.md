# Pressure and pressure sensitivity

Audrey's note pads feel how hard you press. Each note is a feedback loop, and pressure shapes how
that feedback builds up.

## How pressure works

The Feedback knob sets the most feedback a note can have. Pressure does two things at once:

- **How far the feedback goes.** The harder you press, the closer the note's feedback gets to
  the Feedback knob's setting. A light press holds it well below; a firm press takes it closer.
- **How fast it gets there.** Pressure is also the note's feedback "attack". Press hard and the
  note blooms quickly; press lightly and it grows in slowly.

So a gentle touch gives a soft note that swells in gradually and stays restrained, and a firm
press gives a note that rises fast and stronger. You can move between the two while you hold
the note: press in to push it up, ease off to pull it back.

- **The Feedback knob is the ceiling.** However hard you press, a note never goes past it. Turn
  the knob up to give your fingers more room, down to keep things tame.
- **Each pad is separate.** Hold two notes and press one harder: only that note grows.
- **When you let go**, the note keeps the feedback it had at that moment and fades out with the
  Decay fader. So you can swell a note, lift your finger, and let it ring.

If the Feedback knob is very low (below roughly a fifth of its travel), the feedback can't hold
a note, however hard you press.

## Pressure sensitivity

Fingers and playing styles differ, so pressure has three sensitivity levels. They change how much
pressing it takes to reach the Feedback knob's setting, and so how quickly a note comes up:

| Level | Light on Note 2 Pad | A full press gives you | Feels |
|---|---|---|---|
| Low | Yellow | about 60% of the Feedback knob | Gentle and controlled: notes come up slowly and never quite reach the top, with a lot of range for small changes |
| Mid | White | all of the Feedback knob | Balanced: the harder you press, the further and faster the note goes, all the way up |
| High | Red | all of the Feedback knob, already at half pressure | Light and quick: a medium press brings the note up fast and to the top |

Audrey starts at **mid**.

## Changing the sensitivity

Hold **Tap** for half a second, then touch **Note 2 Pad** (second from the left).
Each touch steps to the next level: low → mid → high → low.

While Tap is held, Note 2 Pad's light shows the current level (see the table above).

The new level applies at once, also to notes you're already holding.

## Tips

- Playing slow swells and want fine control? Try **low**, and turn the Feedback knob up a bit to
  make up for it.
- Playing fast, or with a light touch? Try **high**.
- Pressure doesn't affect the drone in drone mode: the drone sits at the Feedback knob's level.
  Notes you play on top of the drone respond to pressure as usual.

## Saving and MIDI

- Each mode in **Audrey Manager** stores its own sensitivity, so a mode can be set up for a
  particular piece or player. Switching modes (Tap + Note 1 Pad) brings back that mode's level.
- Changes you make with Tap + Note 2 Pad last until you switch modes or turn Audrey off; they aren't
  saved.
- There's no MIDI control for sensitivity. MIDI notes don't use the pads' pressure; instead,
  aftertouch from a keyboard raises the feedback: channel aftertouch for all the notes
  sounding, poly aftertouch for each note on its own. Aftertouch can take a note above the
  Feedback knob, up to full feedback.
- The sensitivity applies to aftertouch too. On **low**, a full press on the keyboard lifts
  the feedback 60% of the way to full; on **mid**, all the way; on **high**, all the way from
  about 70% of a full press. As with the pads, a new level applies at once.
