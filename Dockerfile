# Builds the ROM from your own files. How to run it: see the README ("Docker").
# The game code is prebuilt (engine/), so there is no compiler here.
ARG TARGET_PLATFORM=linux/amd64
FROM --platform=${TARGET_PLATFORM} ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391
ARG WITH_MAME=yes
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get -o Acquire::Retries=5 install -y --no-install-recommends \
        python3 python3-numpy python3-scipy python3-pil default-jdk-headless ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# MAME is only for the optional MD+ music (--mdplus). Skip this large download with --build-arg WITH_MAME=no
RUN [ "$WITH_MAME" != yes ] || { apt-get update && apt-get -o Acquire::Retries=5 install -y --no-install-recommends mame && rm -rf /var/lib/apt/lists/*; }
# no screen or sound card in the container: MAME renders the sound into a file
ENV SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=/tmp MAME=/usr/games/mame PATH=/usr/games:$PATH

# record the installed versions in /etc/ikari-versions
RUN { . /etc/os-release; echo "os: $PRETTY_NAME"; \
      dpkg-query -W -f='${Package}=${Version}\n' python3 python3-numpy python3-scipy python3-pil default-jdk-headless mame 2>/dev/null; \
      python3 --version; java -version 2>&1 | head -1; \
    } > /etc/ikari-versions && cat /etc/ikari-versions && javac -version && python3 -c 'import numpy, scipy, PIL; print("python modules ok")'
COPY . /ikari
WORKDIR /data
ENTRYPOINT ["python3", "/ikari/byo/build_ikari.py", "--work", "/tmp/ikari_work"]
