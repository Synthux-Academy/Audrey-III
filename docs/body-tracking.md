# Body tracking

Body tracking keeps Audrey in tune with the notes you play, whatever the Body knob is set to.

## Why it's there

Every Audrey voice is a string feeding back into a resonating "body". The Body knob sets the "size"
of it. When the body is set without tracking, it has its own resonance, and with the knob low (roughly the
lower half) that resonance takes over: every pad ends up sounding at about the same pitch, set
by the body and not by the note. That can be a great texture, but you lose the scale.

With body tracking on, the body resizes itself to each note as you play it. The body and the
string resonate together, so every pad sounds its own note, and the scale stays clear even with
the Body knob low. The body follows the note through glides, octave changes and the Tune knob.

## Turning it on and off

Hold **Tap** for half a second, then touch **Note 6 Pad** (the rightmost, highest note).
Each touch switches body tracking on or off.

While Tap is held, Note 6 Pad's light shows the state:

| Note 6 Pad light | Body tracking |
|---|---|
| White | On |
| Red | Off |

Body tracking is **on** when Audrey starts. Switching it on or off doesn't jump: the sound glides
from one to the other over about a second, like a slow turn of the Body knob.

## What the Body knob does with tracking on

With tracking on, the Body knob no longer sweeps smoothly. Its travel is split into four steps,
each a different body size matched to the note:

| Body knob | What you hear |
|---|---|
| First quarter (lowest) | Each note rings an octave and a fifth higher, with a thinner sound |
| Second quarter | Each note rings an octave higher |
| Third quarter | Each note rings at its own pitch |
| Last quarter (highest) | Each note at its own pitch, with a fuller resonance |

The whole scale moves together, so it stays in tune in every step. Moving between steps glides
rather than clicks.

With tracking off, the Body knob sweeps smoothly from a small body (low) to a large one (high).

## Tips

- Want melody and clear notes? Leave tracking on.
- Want drones, noise and rough textures where the notes melt together? Turn it off and keep the
  Body knob low.
- With the Low Pass knob turned far down (below about 40%), the sound gets so dark that tracking
  has little to work with, and the notes start to blur again. Open the Low Pass a little if the
  scale disappears.
- In drone mode, the three voices sit on neighbouring Body steps, which gives the drone its
  layered sound.

## Saving and MIDI

- Each mode in **Audrey Manager** stores its own body tracking setting, so you can have one mode
  for clean melodies and another for textures. Switching modes (Tap + Note 1 Pad) brings back that
  mode's setting.
- Changes you make with Tap + Note 6 Pad last until you switch modes or turn Audrey off; they aren't
  saved.
- From MIDI, **CC 85** turns body tracking off (0–63) or on (64–127).
