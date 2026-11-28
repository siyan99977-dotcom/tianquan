#!/usr/bin/env bash
set -eu
original_compiler="$1"
shift
bundle="${AMICE_BUNDLE_ROOT:?Set AMICE_BUNDLE_ROOT to the extracted Amice NDK r30 bundle}"
mode=plain
for arg in "$@"; do
    case "$arg" in
        */HxRemoteRules.cpp|*/HxNetfilter.cpp|*/main.cpp) mode=core ;;
        */Android_draw/draw_Gui.cpp) mode=strings ;;
    esac
done
if [ "$mode" = plain ]; then exec "$original_compiler" "$@"; fi
export AMICE_STRING_ENCRYPTION=true AMICE_STRING_DECRYPT_TIMING=lazy
export AMICE_STRING_ONLY_DOT_STRING=true AMICE_STRING_STACK_ALLOC=false
if [ "$mode" = core ]; then
    export AMICE_FLATTEN=true AMICE_FLATTEN_MODE=basic AMICE_FLATTEN_LOOP_COUNT=1
    export AMICE_BOGUS_CONTROL_FLOW=true AMICE_BOGUS_CONTROL_FLOW_MAX_REGIONS=1
    export AMICE_INDIRECT_CALL=false AMICE_INDIRECT_BRANCH=true
    export AMICE_INDIRECT_BRANCH_FLAGS=encrypt_block_index,shuffle_table
    export AMICE_MBA=true AMICE_MBA_FLOAT_REGIONS=false
    export AMICE_MBA_MAX_INSTRUCTIONS=32 AMICE_MBA_MAX_ADDED_INSTRUCTIONS=512
fi
export RUST_LOG=amice=info
printf '[protect] %s\n' "$mode" >&2
exec "$bundle/amice/bin/amice-clang++" "$@"
