#!/bin/sh
# Runs all unit tests, and says first whether Vulkan's validation layer watches them: `blood test` shows nothing of
# tests that pass. With BOGO_NEED_VALIDATION=1 tests that draw fail without the layer.
#
# usage: tests/units.sh [options of `blood test`]
#   LAYER   folder with VkLayer_khronos_validation.json, if the layer isn't installed in the system
set -u
BLOOD=${BLOOD:-blood}
[ -z "${LAYER:-}" ] || export VK_LAYER_PATH="$LAYER"
cd "$(dirname "$0")/.."
# Blood remembers what passed, but not whether the layer was there.
export BLOOD_NO_VERDICT_CACHE=1
said=$("$BLOOD" test --release --show-output -k "the validation layer is there, or it is said" 2>&1) || { echo "$said"; exit 1; }
line=$(echo "$said" | grep '^validation: ') || { echo "$said"; echo "nothing said whether the validation layer is there"; exit 1; }
echo "$line"
"$BLOOD" test --release "$@"
status=$?
echo "$line"
exit $status
