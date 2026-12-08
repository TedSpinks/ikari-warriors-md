# Build Ikari Warriors for the Mega Drive in a container: nothing to install except Docker.
#   docker build -t ikari-md .
#   docker run --rm --platform linux/amd64 -v "${PWD}:/data" ikari-md /data/YOUR_DISK.adf --out /data/ikari.md [--arcade /data/ikari.zip] [--sega /data/ROM.zip] [--mdplus]
# Your files stay on your machine: the container reads them from the folder you mount and writes the ROM next to them.
#
# Everything is pinned, so the image gives the same tools whenever you build it:
#  - the base image by digest: the exact Ubuntu 24.04 image;
#  - every Ubuntu package comes from one dated snapshot of the Ubuntu archive (UBUNTU_SNAPSHOT below), so the versions written here stay installable for good;
#  - the SGDK tune tool ships in THIRD_PARTY/ (checked against a SHA-256 by the build); nothing is downloaded from the internet;
#  - the game code is prebuilt (engine/), so there is no compiler in this image.
# The image is always the Intel/AMD (amd64) one, because only the amd64 Ubuntu archive has dated snapshots (snapshot.ubuntu.com);
# on Apple Silicon and other ARM computers Docker runs it through emulation (same result).
# Versions (Ubuntu 24.04.5): Python 3.12.3, numpy 1.26.4, scipy 1.11.4, Pillow 10.2.0, OpenJDK 21, MAME 0.264.
# Every build also writes the exact versions it got to /etc/ikari-versions.
# To move to newer packages on purpose: change UBUNTU_SNAPSHOT and the versions, rebuild, and check the ROM's MD5 (see README.md).
# The compiler image for developers, with every version pinned the same way, is Dockerfile.engine.
ARG TARGET_PLATFORM=linux/amd64
FROM --platform=${TARGET_PLATFORM} ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391
ARG UBUNTU_SNAPSHOT=20261205T120000Z
ARG WITH_MAME=yes
ENV DEBIAN_FRONTEND=noninteractive
# the snapshot server is https, and the bare Ubuntu image has no certificates: get them from the normal archive first
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates && rm -rf /var/lib/apt/lists/*
RUN echo "APT::Snapshot \"${UBUNTU_SNAPSHOT}\";" > /etc/apt/apt.conf.d/99snapshot \
    && apt-get update && apt-get install -y --no-install-recommends \
        python3=3.12.3-0ubuntu2.1 python3-numpy=1:1.26.4+ds-6ubuntu1 python3-scipy=1.11.4-6build1 python3-pil=10.2.0-1ubuntu1.5 \
        default-jdk-headless=2:1.21-75+exp1 ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# MAME for the optional MD+ music tracks (--mdplus). Large download; skip it with:  docker build --build-arg WITH_MAME=no -t ikari-md .
RUN [ "$WITH_MAME" != yes ] || { apt-get update && apt-get install -y --no-install-recommends mame=0.264+dfsg.1-1 && rm -rf /var/lib/apt/lists/*; }
# no screen and no sound card in the container: MAME renders the sound into a file
ENV SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=/tmp MAME=/usr/games/mame PATH=/usr/games:$PATH

# Write down exactly what is installed (read it with:  docker run --rm --platform linux/amd64 --entrypoint cat ikari-md /etc/ikari-versions)
RUN { . /etc/os-release; echo "os: $PRETTY_NAME"; echo "snapshot: ${UBUNTU_SNAPSHOT}"; \
      dpkg-query -W -f='${Package}=${Version}\n' python3 python3-numpy python3-scipy python3-pil default-jdk-headless mame 2>/dev/null; \
      python3 --version; java -version 2>&1 | head -1; \
    } > /etc/ikari-versions && cat /etc/ikari-versions && javac -version && python3 -c 'import numpy, scipy, PIL; print("python modules ok")'
COPY . /ikari
WORKDIR /data
ENTRYPOINT ["python3", "/ikari/byo/build_ikari.py", "--work", "/tmp/ikari_work"]
