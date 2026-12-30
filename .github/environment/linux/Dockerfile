# SPDX-License-Identifier: AGPL-3.0-only
FROM ubuntu:26.04@sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd

RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        bash \
        build-essential \
        ca-certificates \
        ccache \
        cmake \
        curl \
        git \
        libasound2-dev \
        libfontconfig1-dev \
        libfreetype-dev \
        libx11-dev \
        libxcomposite-dev \
        libxcursor-dev \
        libxext-dev \
        libxi-dev \
        libxinerama-dev \
        libxrandr-dev \
        libxrender-dev \
        nodejs \
        ninja-build \
        sudo \
        tar \
        xauth \
        xvfb \
        zstd \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/*
