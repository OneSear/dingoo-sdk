#!/bin/sh
# Lance le banc de mesure dans un conteneur Docker (voir README.md).
# Usage : ./run.sh [test | nom d'un ou de plusieurs tests | qemu | sdk | gcc12 | clean]
set -eu
cd "$(dirname "$0")"
repo=$(cd .. && pwd)
mkdir -p build

docker image inspect dingoo-bench > /dev/null 2>&1 ||
	echo "Première utilisation : préparation de l'image Docker, quelques minutes."
docker build --quiet --tag dingoo-bench - < Dockerfile > /dev/null

# Le dépôt est monté en lecture seule : seul bench/build/ peut changer.
exec docker run --rm --init --network none --user "$(id -u):$(id -g)" \
	--volume "$repo:/repo:ro" --volume "$repo/bench/build:/repo/bench/build" \
	--workdir /repo/bench dingoo-bench \
	sh -c 'exec make --no-print-directory --output-sync -j"$(nproc)" "$@"' make "$@"
