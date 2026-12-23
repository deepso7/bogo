#!/bin/sh
# Runs one command in the build container, with the corpus folder at /c.
#
# usage: in-container.sh CORPUS COMMAND
#
# The machine is shared, so everything that compiles goes through here: one build at a time, on two
# processors and with 3 GB of memory. The build scripts start two jobs, whatever JOBS asks for.
set -eu
corpus=$(cd "$1" && pwd)
exec 9> "$corpus/.building"
flock -n 9 || { echo "another build is running" >&2; exit 1; }
exec nice -n 19 docker run --rm --init --cpus 2 --memory 3g --memory-swap 3g -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$corpus:/c" -w /c bogo-corpus bash -c "$2"
