# spotykach-mk2
This repository currently contains a fork of spotykach, marking as the starting point for miniaudrey development. 
The following major tasks will be done:
- [ ] Remove spotykach specific classes
- [ ] Include an audrey sound source and test
- [ ] 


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


### Changelog spotykach vs. audrey vs. touch
- In Audrey Touch we use the params_.register functionality to connect knobs to values. 
I've replaced this by using daisysp::fmap to be able to get the min, max mapped. However, the params_.Register function also has a `smooth_time`. Is there an equivalent of this in spotykach/daisysp world?

- Both audrey touch and spotykach uses a biquad filter. Their codes are similar but not identical. I've used the spotykach's filter instead.
- Dronemode is always related

- I think i moved the delayline to SDRAM. For the quick 'n dirty matter i've just parked audrey inside of spotykach, and got the message that SRAM is overflowing. I'm not very aware of how to resolve these issues, but moving at least causes the firmware to compile