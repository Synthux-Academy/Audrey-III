# MiniAudrey Synth Boilerplate

This repository currently contains a boilerplate for building SynthUX prototypes, using code from Spotykach, Audrey, and the DaisySP library. Fork it, hack it, stretch it, and if you come up with anything interesting for the boilerplate, plz contribute it!


### Getting started
For more info on getting the C++ toolchain, please see the [documentation of daisy](https://daisy.audio/tutorials/cpp-dev-env/#follow-along-with-the-video-guide).

**Clone the repository**
   ```bash
   git clone --recurse-submodules https://github.com/Synthux-Academy/MiniAudrey.git
   cd MiniAudrey
   ```

**Build the required libraries**
   ```bash
   cd lib/DaisySP
   make
   cd ../libDaisy
   make
   cd ../..
   ```
### Build & Upload

**Compile the firmware:**
```bash
make clean
make
```
this creates a `.bin` file in your `build` directory, which can be used to upload using the [web tool](https://flash.daisy.audio/).

To do it directly from the terminal, you can run:
**Upload to hardware:**
```bash
make program-dfu
```

### VS code
In the `.vscode` folder, you'll find some configuration for VS code. VS Code uses intellisense for things like code completion, and the ability to easily navigate the project by clicking on filenames. It'll also flag issues. Review the configuration in the `vscode` folder if it's not working for your setup. 

#### Tasks
You can run tasks with `cmd`+`shift`+`p` and then find `run task`. The tasks make it a little bit faster to run the various make commands. For example, if you've set up the `build` task, compiling and uploading firmware is as fast as running `cmd`+`shift`+`b` (on a mac, plz add for the windows).

### Using STLINK
- Compile & upload your firmware, and power the hardware as you did before
- Connect the STLINK
- Now in the debugger view (left side of VS code) place a breakpoint. The code will now pause when it hits that breakpoint
- Because of the optimisation of the code, your breakpoint might not be on the exact same line. A fix is to add `volatile auto a = 1;` to the line (compile and upload) and place your breakpoint there.

## Boilerplate
This repo contains a boilerplate for working with the SynthUX hardware. It's based on the spotykach, but more stripped down. The hardware can include:

- Daisy 
- Audio in
- Audio out
- LED's & LED ring
- Headphones out
- Potentiometers
- Switches
- Sliders
- Touchpads
- CV in/out *currently not in the boilerplate*
- MIDI *not yet implemented*
- SD Cards *not yet implemented*

#### Your hardware
Your prototype is most likely different from the boilerplate. You might have more knobs, or no knobs at all, or your knobs do different things. All of this can be configured in 

The hardware can be configured in :
- `src/hw/hardware.h`
Contains enums for hardware (pots, sliders, leds, touchpads) used troughout the code (like `Hardware::LED_ALT` references the LED behind the ALT touch pad). Change these to your hardware.
- `src/hw/hardware.cpp`
Here we specifcally assign pots to pins. 

The boilerplate is set up with the following controls:
![Knob Map](knob_map.png) 
NOTE: this knob map is not fully up to date!

#### Your code
Instead of highlighting the entire codebase, here are a few highlights of the codebase.

![Code graph](graphviz.svg)

Editable via [graphviz](https://dreampuf.github.io/GraphvizOnline/?engine=dot#digraph%20G%20%7B%0A%20%20rank%20%3D%20%22same%22%3B%0A%0A%20%20node%20%5B%0A%20%20%20%20shape%20%3D%20box%2C%0A%20%20%20%20color%20%3D%20black%2C%0A%20%20%20%20fillcolor%20%3D%20yellow%2C%0A%20%20%20%20style%20%3D%20filled%0A%20%20%5D%3B%0A%0A%20%20edge%20%5Blblstyle%3D%22above%2C%20sloped%22%5D%3B%0A%20%20color%20%3D%20red%3B%0A%0A%20%20app%20-%3E%20UI%3B%0A%20%20app%20-%3E%20Hardware%3B%0A%20%20app%20-%3E%20Settings%3B%0A%20%20app%20-%3E%20Core%3B%0A%0A%20%20Core%20-%3E%20SynthEngine%3B%0A%20%20Core%20-%3E%20ParameterManager%3B%0A%20%20Core%20-%3E%20Envelope%3B%0A%20%20Core%20-%3E%20Modulator%3B%0A%20%20Core%20-%3E%20SynClock%3B%0A%0A%20%20UI%20-%3E%20UILeds%3B%0A%0A%20%20Modulator%20-%3E%20LFO%3B%0A%20%20Modulator%20-%3E%20Follower%3B%0A%20%20Modulator%20-%3E%20EnvelopeA%3B%0A%20%20Modulator%20-%3E%20EnvelopeB%3B%0A%0A%20%20Envelope%20-%3E%20SynthEngine%20%5Bstyle%3D%22dotted%22%5D%3B%0A%0A%20%20UILeds%20%20%20%20%20%20%20%20%20%20%20%20%5Blabel%3D%22UI%20LEDs%22%5D%3B%0A%20%20ParameterManager%20%20%5Blabel%3D%22Parameters%22%5D%3B%0A%20%20app%20%20%20%20%20%20%20%20%20%20%20%20%20%20%20%5Blabel%3D%22App%22%5D%3B%0A%20%20SynthEngine%20%20%20%20%20%20%20%5Bfill%3D%22yellow%22%5D%3B%0A%0A%20%20%7B%20rank%20%3D%20same%3B%20ParameterManager%3B%20SynthEngine%3B%20Envelope%3B%20Modulator%3B%20SynClock%3B%20%7D%0A%7D%0A)

##### App
The starting point, includes the audiocallback & DAC functionality. 
##### Hardware
Configure your hardware here, connects functionality of the UI to the hardware
##### UI
Everything related to the user interface: touch pad handles, knob changes, switches, etc. Calls various functions troughout the codebase to interact with the interface.
##### UI Leds
LED & LED Ring behaviour. Includes reusable functions for (for example) showing knob values on the LED ring.
##### Settings
Currently not in use, for future saving etc. of settings
##### Core
The umbrella around everything related to your instrument: initialises the clock, the modulators and the synth engine
##### SynthEngine
The sound source. Currently this includes the audrey synth engine, but can be replaced with anything. Includes a lot of functions that modify the synth (for example, setting frequencies, etc).
##### ParameterManager
Central place for storing parameters and their modulation. Serves as a hub that connects all of the parameter values (for instance, frequency), and how much they should be modulated. 
In the future, this can also be the place to store and recall patches. 

In the core.ui.cpp, paramter values are connected to the interface (knobs e.g.), and the synthengine (what should the parameter do). Additionally, in the interface there is a _process_modulator_pads() function, which either stores the value of the parameter, OR, if a modulator pad is touched, stores the attenuation amoount. 

In the LED ring, we display the current value of a parameter in white, and the modulation in blue. In here, modulation is using the `get_modulation`  function, that combines all modulators (LFO, envelopes, etc) and multiplies it by its attenuated value. 

When setting an attenuation amount, the current value is taken into account. For example, if the value of your frequency is 0.4f, we can attenuate around that, so 0.4 in the negative, and 0.6 in the positive. This also causes the following issue in need of some magic math/clamping business:

If you've put your frequency at 0.4, then attenuate that frequency with 0.6. Then, you decide to put the frequency at 0.8, you can no longer reach your attenuated value since its out of bounds. 

You can clear modulations with ALT+CLEAR


##### ADEnvelope
There are a couple of envelopes. One main one, connected to the synth engine, and 2 more, part of the modulator.
##### Modulator
Contains all modulation sources (LFO, envelopes, followers).
##### SynClock
The main clock. Includes functionality for external clocks, and tap to set tempo.


