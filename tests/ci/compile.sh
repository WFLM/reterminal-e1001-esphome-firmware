#!/usr/bin/env bash
# Run ESPHome from Docker on a CI config in this directory. The image comes
# from GHCR (the same images as Docker Hub), which does not rate-limit the
# shared GitHub runner addresses.
#   tests/ci/compile.sh <esphome version> [command=compile] [file=e1001.yaml]
#
# The repo is mounted at /repo and a user-owned cache at /cache. Without a
# /cache mount the image entrypoint puts the PlatformIO/ESP-IDF caches under
# /config/.esphome, which a non-root user cannot create. ESPHOME_NOGITIGNORE
# stops ESPHome from writing a .gitignore that would hide secrets.yaml.
#
# Four configs must fail validation (exit code != 0), and CI greps for the error:
#   `config missing_pages.yaml` prints
#     'pages' is a required option for [reterminal_e1001].
#   `config https_page.yaml` prints
#     Only plain http:// URLs are supported.
#   `config no_host_page.yaml` and `config empty_port_page.yaml` print
#     The page URL needs a host and a valid port
set -euo pipefail

version=${1:?usage: compile.sh <esphome version> [command] [file]}
command=${2:-compile}
file=${3:-e1001.yaml}

repo=$(cd "$(dirname "$0")/../.." && pwd)
cache=${E1001_CI_CACHE:-$repo/tests/ci/.cache}/$version
mkdir -p "$cache"

pull=missing
[ "$version" = latest ] && pull=always

run() {
  docker run --rm --pull "$pull" \
    -v "$repo":/repo -v "$cache":/cache -w /repo/tests/ci \
    --user "$(id -u):$(id -g)" -e HOME=/tmp -e ESPHOME_NOGITIGNORE=1 \
    "ghcr.io/esphome/esphome:$version" "$@"
}

run version
run "$command" "$file"
