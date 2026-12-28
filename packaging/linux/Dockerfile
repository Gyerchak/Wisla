FROM ubuntu:24.04
COPY Wisla-*.deb /tmp/wisla.deb
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends /tmp/wisla.deb fonts-noto-core qt6-wayland
ENV HOME=/data XDG_DATA_HOME=/data XDG_CONFIG_HOME=/data/config XDG_CACHE_HOME=/data/cache
WORKDIR /data
USER 1000:1000
ENTRYPOINT ["/usr/bin/wisla"]
