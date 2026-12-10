# Build Ikari Warriors for the Mega Drive in a container: nothing to install except Docker.
#   docker build -t ikari-md .
#   docker run --rm --platform linux/amd64 -v "${PWD}:/data" ikari-md /data/YOUR_DISK.adf --out /data/ikari.md [--arcade /data/ikari.zip] [--sega /data/ROM.zip] [--mdplus]
# Your files stay on your machine: the container reads them from the folder you mount and writes the ROM next to them.
#
# What is fixed:
#  - the base image by digest: the exact Ubuntu 24.04 image; the packages (Python, numpy, scipy, Pillow, Java, MAME) come from the normal
#    Ubuntu 24.04 archive, which only gets bug and security fixes within the release;
#  - the SGDK tune tool ships in THIRD_PARTY/ (checked against a SHA-256 by the build); nothing is downloaded from the internet;
#  - the game code is prebuilt (engine/), so there is no compiler in this image.
# The ROM's MD5 in README.md tells you whether the result is right. Every build writes the exact versions it got to /etc/ikari-versions.
# Until December 2026 the packages came from a dated snapshot of the archive (snapshot.ubuntu.com); that server was too slow and unreliable.
# The image is the Intel/AMD (amd64) one; on Apple Silicon and other ARM computers Docker runs it through emulation (same result).
# The compiler image for developers is Dockerfile.engine.
ARG TARGET_PLATFORM=linux/amd64
FROM --platform=${TARGET_PLATFORM} ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391
ARG WITH_MAME=yes
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get -o Acquire::Retries=5 install -y --no-install-recommends \
        python3 python3-numpy python3-scipy python3-pil default-jdk-headless ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# MAME for the optional MD+ music tracks (--mdplus). Large download; skip it with:  docker build --build-arg WITH_MAME=no -t ikari-md .
RUN [ "$WITH_MAME" != yes ] || { apt-get update && apt-get -o Acquire::Retries=5 install -y --no-install-recommends mame && rm -rf /var/lib/apt/lists/*; }
# no screen and no sound card in the container: MAME renders the sound into a file
ENV SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=/tmp MAME=/usr/games/mame PATH=/usr/games:$PATH

# Write down exactly what is installed (read it with:  docker run --rm --platform linux/amd64 --entrypoint cat ikari-md /etc/ikari-versions)
RUN { . /etc/os-release; echo "os: $PRETTY_NAME"; \
      dpkg-query -W -f='${Package}=${Version}\n' python3 python3-numpy python3-scipy python3-pil default-jdk-headless mame 2>/dev/null; \
      python3 --version; java -version 2>&1 | head -1; \
    } > /etc/ikari-versions && cat /etc/ikari-versions && javac -version && python3 -c 'import numpy, scipy, PIL; print("python modules ok")'
COPY . /ikari
WORKDIR /data
ENTRYPOINT ["python3", "/ikari/byo/build_ikari.py", "--work", "/tmp/ikari_work"]
