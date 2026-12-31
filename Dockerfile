# The image that ships. It holds the exact program the pipeline tested, and uses
# the same Debian release as ci/Dockerfile so that the C library matches.
FROM debian:trixie-slim

# "build" is for this computer; the pipeline uses "build-cloud" for the server.
ARG BUILD_DIR=build
COPY --chmod=755 ${BUILD_DIR}/calc-server /usr/local/bin/calc-server

ARG APP_VERSION=dev
ENV APP_VERSION=${APP_VERSION}

USER 10001:10001
EXPOSE 8080
ENTRYPOINT ["/usr/local/bin/calc-server"]
