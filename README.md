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


