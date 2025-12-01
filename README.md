# spotykach-mk2
This repository currently contains a fork of spotykach, marking as the starting point for miniaudrey development.
Here are the inputs mapped
![Knob Map](knob_map.png) 

## Run the repo

After cloning this repo, run
```SHELLL
cd lib/DaisySP
make
cd ../libDaisy
make
```

Then, to compile, from root run
```SHELL
make clean
make
```

And upload it to your hardware using `make program-dfu`.


### Using STLINK
- Compile & upload your firmware, and power the hardware as you did before
- Connect the STLINK
- Now in the debugger view (left side of VS code) place a breakpoint. The code will now pause when it hits that breakpoint
- Because of the optimisation of the code, your breakpoint might not be on the exact same line. A fix is to add `volatile auto a = 1;` to the line (compile and upload) and place your breakpoint there.

### Changelog spotykach vs. audrey vs. touch
- In Audrey Touch we use the params_.register functionality to connect knobs to values. 
I've replaced this by using daisysp::fmap to be able to get the min, max mapped. However, the params_.Register function also has a `smooth_time`. Is there an equivalent of this in spotykach/daisysp world?
- Both audrey touch and spotykach uses a biquad filter. Their codes are similar but not identical. I've used the spotykach's filter instead.
- Dronemode is always enabled
- I think i moved the delayline to SDRAM. For the quick 'n dirty matter i've just parked audrey inside of spotykach, and got the message that SRAM is overflowing. I'm not very aware of how to resolve these issues, but moving at least causes the firmware to compile

- I've deleted the following classes from miniaudrey:
  - vox
  - generator
  - drifter
  - FX and their classes *can be re-added later*
  - track
    *had to comment out some references in the buffer.sdram. should revisit this at a later point*
  - deck
    *part of the deck functionality, such as modulation, is moved a level up to the core. Since the current firmware (audrey in spotykach) will still need some difference between A side and B side, i've changed the enum to Modulator instead of Deck*
  - driver
    *I was in doubt wether to delete the driver class, as it also intergrates the clock. I've deleted it for now, as there are a lot of references in there for deck that i don't want to change right now. Once we'll re-include the clock, the driver class could also be returned*
- I've deleted the functionality of CV. The functions itself are still there but they currently do nothing.
- I left in the calibration firmware. Although maybe it makes sense to at some point create a specific hardware calibration & test firmware? 
- Touch firmware. is using casing like SetStringPitch, spotykach style would be set_string_pitch (and _set_string_pitch for private). Which is preferred?  > set_string_pitch

- To manage all modulations, i created the ParameterManager. As its still a bit a of a proof of concept, the only function in the feedbacksynthengine that makes use of it is the frequency. But, you can set the frequency with a knob, attach modulation, and then the modulation is calculated. The parametermanager acts as a single-source-of-truth for all modulatable parameters of the synthesizer. 

- Since miniaudrey is a lot about patching, i wanted to expose the 2 LFO values to be more accessible from anywhere. I made it so during the LFO.process function the out is stored as a local float.
- Since there is no more CV out, DACCallback is no longer called. In order to still process the LFO values, I moved _mod.process(out_a[0]); to CORE::Process


```cppcheck --enable=style,unusedFunction --inconclusive src/ *.cpp```
```cppcheck --enable=all --inconclusive src/ *.cpp 2>&1 | grep -E "(class|unused|never used)"```


## Questions
- Since we only 1 LED ring we might be able to set the max brightness back to 100%
- Can it be that the pots are more noisy?