#!/bin/sh
# Lance le banc de mesure dans un conteneur Docker (voir README.md).
# Usage : ./run.sh [test | nom d'un ou de plusieurs tests | qemu | sdk | origine | vitesse | gcc12 | clean]
set -eu
cd "$(dirname "$0")"
repo=$(cd .. && pwd)
mkdir -p build

# Le SDK d'origine, tel qu'il était avant les corrections, sert de point de comparaison
original=74c3184
if [ ! -d build/original ]; then
	git cat-file -e "$original^{commit}" || {
		echo "Le SDK d'origine (commit $original) manque dans ce dépôt. Pour l'obtenir : git fetch --unshallow" >&2
		exit 1
	}
	rm -rf build/original.tmp && mkdir build/original.tmp
	git -C .. archive "$original" dingoo_sdk | tar -x -C build/original.tmp
	mv build/original.tmp build/original
fi

docker image inspect dingoo-bench > /dev/null 2>&1 ||
	echo "Première utilisation : préparation de l'image Docker, quelques minutes."
docker build --quiet --tag dingoo-bench - < Dockerfile > /dev/null

# Le dépôt est monté en lecture seule : seul bench/build/ peut changer.
exec docker run --rm --init --network none --user "$(id -u):$(id -g)" \
	--volume "$repo:/repo:ro" --volume "$repo/bench/build:/repo/bench/build" \
	--workdir /repo/bench dingoo-bench \
	sh -c 'exec make --no-print-directory --output-sync -j"$(nproc)" "$@"' make "$@"
