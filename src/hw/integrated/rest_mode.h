#pragma once

// Auto-sleep (rest mode), integrated build only: the state shared between the
// audio callback, the TIM5 tick and the main loop. Spec: specs/auto-sleep.md.
// The logic is in rest_logic.h; app.cpp runs it.

#include "rest_logic.h"

namespace synthux {
namespace rest {

// Idle-breaking events, one single-writer counter per source (rest_logic.h)
Activity& GetActivity();

// Audio side of rest. target_rest is written by the main loop only; muted by the
// audio callback only; fade belongs to the audio callback.
struct AudioShared
{
    volatile bool target_rest = false; // fade out and stop the DSP
    volatile bool muted       = false; // faded to 0, DSP stopped
    Fade          fade;
};
AudioShared& GetAudio();

} // namespace rest
} // namespace synthux
