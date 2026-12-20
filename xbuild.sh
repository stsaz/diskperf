#!/bin/bash
# diskperf: cross-build for Linux/AMD64

OS=${OS:-linux}
CPU=${CPU:-amd64}
ARGS=${@@Q}

IMAGE_NAME=diskperf-debtx-builder
CONTAINER_NAME=diskperf_debtx_build

set -xe

DP_DIR="$(dirname "$0")"

if ! podman container exists $CONTAINER_NAME ; then
  if ! podman image exists $IMAGE_NAME ; then
    # Create builder image
    podman build -t $IMAGE_NAME -f "$DP_DIR/builder/Dockerfile.$OS-$CPU" .
  fi

  # Create builder container
  podman create --attach --tty \
    -v "$(pwd)":/build:Z \
    -v "$DP_DIR/..":/src:Z \
    --workdir /build \
    --name $CONTAINER_NAME \
    $IMAGE_NAME \
    sleep 3600
fi

if ! podman container top $CONTAINER_NAME ; then
  # Start container in background
  podman start --attach $CONTAINER_NAME &
  # Wait until the container is ready
  while ! podman container top $CONTAINER_NAME ; do
    sleep .5
  done
fi

ODIR=_$OS-$CPU
JOBS=$(nproc)

# Prepare build script
cat >build.sh <<EOF
set -xe

export PATH=\$PATH:/usr/lib/llvm-19/bin
mkdir -p $ODIR
make -j$JOBS \
 -C $ODIR \
 -f /src/diskperf/Makefile \
 ROOT=/src \
 COMPILER=clang \
 $ARGS_OS \
 $ARGS
EOF

# Build inside the container
podman exec $CONTAINER_NAME \
  bash build.sh
