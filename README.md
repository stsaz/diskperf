diskperf is a small utility for testing storage devices on Linux.

It can report:
* Read speed
* Latency (max/min/avg)


## Build

	git clone https://github.com/stsaz/ffbase
	git clone https://github.com/stsaz/ffsys
	git clone https://github.com/stsaz/diskperf
	cd diskperf
	./xbuild.sh


## Usage

	$ ./diskperf
	diskperf v0.2
	Usage:
	 diskperf [OPTIONS] DEVICE

	OPTIONS:
	 block N     Block size (=64k)
	 queue N     Queue length (=1)
	 start N     Starting offset
	 interval N  Interval for printing statistics, msec (=500). 0:disable
	 time N      Auto-stop after, sec
	 row         Output info by rows
	 help        Show help


## Example

	sudo ./diskperf /dev/sda

	abs time:                           9999 msec
	abs data read:                   2732928 KB
	op speed:                           4270 op/sec
	read speed:                       273320 KB/sec
	max read time:                     37303 usec
	avg read time:                       233 usec
	min read time:                       182 usec
	io_submit delay:                      26 usec
