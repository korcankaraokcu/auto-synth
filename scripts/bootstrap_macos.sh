#!/usr/bin/env bash
#
# Configure and build auto-synth on macOS.
#
# Checks the toolchain, configures CMake, and builds the tools and the test
# suite.
#
# This exists because the interesting failure in this build is not a build
# error: a missing C compiler makes JUCE refuse to configure with a message
# that does not mention C, which is not obvious the first time.
#
# Usage:
#   ./scripts/bootstrap.sh
#   ./scripts/bootstrap.sh --config Debug --skip-tests

set -euo pipefail

usage() {
    cat <<'EOF'
Usage: bootstrap.sh [--config Release|RelWithDebInfo|Debug] [--skip-tests]
EOF
}

CONFIG='Release'
SKIP_TESTS=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --config|-c)
            CONFIG="${2:?--config needs a value}"
            shift 2
            ;;
        --config=*)
            CONFIG="${1#*=}"
            shift
            ;;
        --skip-tests)
            SKIP_TESTS=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

case "$CONFIG" in
    Release|RelWithDebInfo|Debug) ;;
    *)
        echo "Invalid config '$CONFIG'. Expected Release, RelWithDebInfo or Debug." >&2
        exit 2
        ;;
esac

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
plugin_dir="$repo_root/plugin"
build_dir="$plugin_dir/build"

write_step() {
    printf '\n==> %s\n' "$1"
}

write_problem() {
    printf '    %s\n' "$1"
}

# --- toolchain ------------------------------------------------------------

write_step 'Checking the toolchain'

if ! command -v cmake >/dev/null 2>&1; then
    write_problem 'cmake was not found on PATH.'
    write_problem 'Install it from https://cmake.org/download/ or with: brew install cmake'
    echo 'cmake is required' >&2
    exit 1
fi
cmake_version="$(cmake --version | head -n 1)"
printf '    %s\n' "$cmake_version"

# JUCE 8 needs a C compiler as well as a C++ one, and says so only obliquely.
# On macOS both come from the Xcode Command Line Tools.
if ! xcode-select -p >/dev/null 2>&1; then
    write_problem 'Xcode Command Line Tools were not found.'
    write_problem 'Install them with: xcode-select --install'
    echo 'Xcode Command Line Tools are required' >&2
    exit 1
fi
xcode_path="$(xcode-select -p)"
printf '    %s\n' "$xcode_path"

for cc in cc c++; do
    if ! command -v "$cc" >/dev/null 2>&1; then
        write_problem "'$cc' was not found on PATH."
        write_problem 'JUCE compiles C sources as well as C++; both compilers must be present.'
        echo "a C and C++ compiler are required ($cc is missing)" >&2
        exit 1
    fi
done

# --- configure ------------------------------------------------------------

write_step "Configuring ($CONFIG)"
printf '    JUCE and Catch2 are fetched on the first run; expect a few minutes.\n'

configure_args=(-S "$plugin_dir" -B "$build_dir")
if [[ "$SKIP_TESTS" -eq 1 ]]; then
    configure_args+=(-DAUTOSYNTH_BUILD_TESTS=OFF)
fi

cmake "${configure_args[@]}" || { echo "cmake configure failed" >&2; exit 1; }

# --- build ----------------------------------------------------------------

targets=(autosynth)
if [[ "$SKIP_TESTS" -eq 0 ]]; then
    targets+=(autosynth_tests)
fi

write_step "Building: ${targets[*]}"
cmake --build "$build_dir" --config "$CONFIG" --target "${targets[@]}" \
    || { echo 'build failed' >&2; exit 1; }

# --- test -----------------------------------------------------------------

if [[ "$SKIP_TESTS" -eq 0 ]]; then
    write_step 'Running tests'
    ctest --test-dir "$build_dir" -C "$CONFIG" --output-on-failure \
        || { echo 'tests failed' >&2; exit 1; }
fi

# --- summary --------------------------------------------------------------

write_step 'Done'
printf '    %s\n' "$build_dir/artefacts/$CONFIG/autosynth"
printf '    Run it with a verb: fit, diff, render, probe, score, eval, selftest.\n'
printf '\n'
printf '    Vital must be installed: it is the synth, and the test suite renders through it.\n'
printf '    macOS VST3 locations checked: ~/Library/Audio/Plug-Ins/VST3, /Library/Audio/Plug-Ins/VST3\n'
