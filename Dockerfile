# Headless Linux server image. Build with:
#   docker build -t ashen-depths-server .
#   docker run --rm -p 7777:7777/tcp ashen-depths-server
#
# The graphical client is intentionally not built here: it needs a desktop
# with OpenGL and X11/Wayland, while this image is meant for a cheap VPS.
FROM ubuntu:24.04 AS build

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential cmake git ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release \
        -DGAMZA_BUILD_CLIENT=OFF -DGAMZA_BUILD_TESTS=OFF \
    && cmake --build /build -j"$(nproc)"

FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        libstdc++6 libgcc-s1 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=build /build/bin/gamza_server /app/gamza_server
COPY --from=build /build/bin/libgamza_core.so /app/libgamza_core.so
ENV LD_LIBRARY_PATH=/app

EXPOSE 7777/tcp
ENTRYPOINT ["/app/gamza_server", "--bind", "0.0.0.0", "--port", "7777"]
