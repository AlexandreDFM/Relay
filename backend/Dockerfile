# syntax=docker/dockerfile:1

# ---- Build ------------------------------------------------------------------
FROM debian:trixie AS build

RUN apt-get update \
    && apt-get install -y --no-install-recommends g++ cmake ninja-build libboost-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY CMakeLists.txt CMakePresets.json ./
COPY cmake cmake
COPY migrations migrations
COPY include include
COPY src src
COPY seed seed

RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRELAY_BUILD_TESTS=OFF \
    && cmake --build build \
    && cmake --install build --prefix /opt/relay --strip

# ---- Runtime ----------------------------------------------------------------
FROM debian:trixie-slim

RUN useradd --system --create-home --home-dir /home/relay relay \
    && mkdir -p /data \
    && chown relay:relay /data

COPY --from=build /opt/relay /opt/relay

ENV RELAY_HOST=0.0.0.0 \
    RELAY_PORT=8080 \
    RELAY_DATA_DIR=/data \
    RELAY_SEED_DIR=/opt/relay/share/relay/seed \
    RELAY_LOG_LEVEL=info

USER relay
VOLUME ["/data"]
EXPOSE 8080

HEALTHCHECK --interval=10s --timeout=3s --start-period=5s --retries=3 \
    CMD bash -c 'exec 3<>/dev/tcp/127.0.0.1/${RELAY_PORT}' || exit 1

ENTRYPOINT ["/opt/relay/bin/relay_socket_server"]
