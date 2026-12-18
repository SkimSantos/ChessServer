# syntax=docker/dockerfile:1

# ---- build-env: toolchain + Drogon (slow, cached; changes rarely) ----
FROM ubuntu:24.04 AS build-env
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build git ca-certificates pkg-config \
        libgtest-dev libjsoncpp-dev uuid-dev zlib1g-dev libssl-dev libpq-dev \
        stockfish \
    && rm -rf /var/lib/apt/lists/*
ARG DROGON_TAG=v1.9.14
RUN git clone --depth 1 --branch ${DROGON_TAG} --recurse-submodules --shallow-submodules \
        https://github.com/drogonframework/drogon.git /tmp/drogon \
    && cmake -S /tmp/drogon -B /tmp/drogon/build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
        -DBUILD_EXAMPLES=OFF -DBUILD_CTL=OFF -DBUILD_TESTING=OFF \
        -DBUILD_POSTGRESQL=ON -DBUILD_MYSQL=OFF -DBUILD_SQLITE=OFF -DBUILD_REDIS=OFF \
    && cmake --build /tmp/drogon/build -j"$(nproc)" \
    && cmake --install /tmp/drogon/build \
    && rm -rf /tmp/drogon
WORKDIR /src

# ---- frontend-build: install, test, bundle the React app ----
FROM node:22-slim AS frontend-build
WORKDIR /frontend
COPY frontend/package.json frontend/package-lock.json ./
RUN npm ci
COPY frontend/ ./
RUN npm test && npm run build

# ---- backend-build: compile the server ----
FROM build-env AS backend-build
COPY backend/ /src/backend/
RUN cmake -S backend -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build -j"$(nproc)" --target chesstrain

# ---- runtime ----
FROM ubuntu:24.04 AS runtime
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        libjsoncpp25 libuuid1 zlib1g libssl3t64 libpq5 stockfish ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /app/public /app/data/openings \
    && useradd -r -u 10001 -M -d /nonexistent -s /usr/sbin/nologin app
# Opening book: lichess-org/chess-openings pinned to a commit.
ARG OPENINGS_COMMIT=48a8c0e733facfdc9a3723fe882e51ec28014074
ADD --chmod=644 https://raw.githubusercontent.com/lichess-org/chess-openings/${OPENINGS_COMMIT}/a.tsv /app/data/openings/a.tsv
ADD --chmod=644 https://raw.githubusercontent.com/lichess-org/chess-openings/${OPENINGS_COMMIT}/b.tsv /app/data/openings/b.tsv
ADD --chmod=644 https://raw.githubusercontent.com/lichess-org/chess-openings/${OPENINGS_COMMIT}/c.tsv /app/data/openings/c.tsv
ADD --chmod=644 https://raw.githubusercontent.com/lichess-org/chess-openings/${OPENINGS_COMMIT}/d.tsv /app/data/openings/d.tsv
ADD --chmod=644 https://raw.githubusercontent.com/lichess-org/chess-openings/${OPENINGS_COMMIT}/e.tsv /app/data/openings/e.tsv
WORKDIR /app
COPY --from=backend-build /src/build/chesstrain /app/chesstrain
COPY backend/sql/ /app/sql/
COPY --from=frontend-build /frontend/dist/ /app/public/
# Everything above stays root-owned and read-only to the server; it writes only to /tmp (uploads).
USER app
EXPOSE 8080
CMD ["/app/chesstrain"]
