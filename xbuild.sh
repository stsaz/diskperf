#!/bin/bash

# diskperf: build for Linux

IMAGE_NAME=diskperf-debianbw-builder
CONTAINER_NAME=diskperf_debianBW_build
ARGS=${@@Q}

set -xe

image() {
	cat <<EOF | podman build -t $IMAGE_NAME -f - .
FROM debian:bookworm-slim
RUN apt update && \
 apt install -y \
  make
RUN apt install -y \
 gcc g++
EOF
}

if ! podman container exists $CONTAINER_NAME ; then
	if ! podman image exists $IMAGE_NAME ; then
		image
	fi

	# Create builder container
	podman create --attach --tty \
	 -v `pwd`/..:/src \
	 -w /src/diskperf \
	 --name $CONTAINER_NAME \
	 $IMAGE_NAME \
	 bash ./build_linux.sh
fi

if ! podman container top $CONTAINER_NAME ; then
	cat >build_linux.sh <<EOF
sleep 600
EOF
	# Start container in background
	podman start --attach $CONTAINER_NAME &
	sleep .5
	while ! podman container top $CONTAINER_NAME ; do
		sleep .5
	done
fi

# Prepare build script
cat >build_linux.sh <<EOF
set -xe

make -j8 \
 $ARGS
EOF

# Build inside the container
podman exec $CONTAINER_NAME \
 bash ./build_linux.sh
