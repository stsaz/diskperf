diskperf is a small utility for testing storage devices on Linux.

It can report:
* Read speed
* Latency (max/min/avg)


## Build

```sh
git clone https://github.com/stsaz/ffbase
git clone https://github.com/stsaz/ffsys
git clone https://github.com/stsaz/diskperf
cd diskperf
./xbuild.sh
```

## Usage

```
diskperf [OPTIONS] DEVICE

OPTIONS:
block N     Block size (=64k)
queue N     Queue length (=1)
start N     Starting offset
interval N  Interval for printing statistics, msec (=1000). 0:disable
time N      Auto-stop after, sec
iteration N Start next iteration after, sec
increment N Increment starting offset for the next iteration
verbose     Output more info
debug       Output debug info
help        Show help
```
