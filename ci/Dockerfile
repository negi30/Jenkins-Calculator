# The build container: every tool the C++ stages need. This is what replaces Maven.
FROM debian:trixie-slim

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates cmake cppcheck g++ libgtest-dev ninja-build valgrind \
    && rm -rf /var/lib/apt/lists/*

# Single-header HTTP library, pinned so that every build uses the same code.
ADD --chmod=644 https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.73.0/httplib.h /usr/local/include/httplib.h
