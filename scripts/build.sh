#!/bin/sh
# Builds with llvm-mingw; everything goes to out/. A new source file needs no change here: files are found by folder.
#   sh scripts/build.sh test [FILTER]   build and run the tests; FILTER is a part of "file.test_name", for example hands_test
#   sh scripts/build.sh mod             RestlessGambler.asi (main.cpp) and RestlessGambler-dev.dll (dev_payload.cpp)
#   sh scripts/build.sh tools           one exe for every tools/*.cpp
# RG_TOOLS is the folder with the compiler and MinHook (no spaces in the path); by default .tools next to this repository's folder.
root=$(cd "$(dirname "$0")/.." && pwd) || exit 1
tools=${RG_TOOLS:-$root/../.tools}
llvm=llvm-mingw-20261215-ucrt-x86_64
hook=minhook-1.3.4

if [ ! -f "$tools/$llvm/bin/mingw32-make.exe" ] || [ ! -f "$tools/$hook/include/MinHook.h" ]; then
  echo "build.sh: no $llvm and $hook in $tools" >&2
  echo "build.sh: set RG_TOOLS to the full path of the folder that holds them" >&2
  exit 1
fi
tools=$(cd "$tools" && pwd -W) || exit 1
cd "$root" || exit 1

build() {
  "$tools/$llvm/bin/mingw32-make.exe" -s -j6 -O -f scripts/rules.mk "BIN=$tools/$llvm/bin" "HOOK=$tools/$hook" "$1"
  code=$?
  built=$(date +%s)
  return $code
}
# This make compares file times in whole seconds: an edit made in the same second as the build would go unnoticed.
# So the script does not end within that second.
trap 'while [ "$(date +%s)" = "$built" ]; do sleep 0.1; done' EXIT

target=$1
[ $# -gt 0 ] && shift
case $target in
  test)
    build tests && out/tests.exe "$@" ;;
  mod)
    if [ -f mod/src/main.cpp ] || [ -f mod/src/dev_payload.cpp ]; then build mod
    else echo "mod: nothing to build yet"; fi ;;
  tools)
    if ls tools/*.cpp >/dev/null 2>&1; then build tools
    else echo "tools: nothing to build yet"; fi ;;
  *)
    echo "usage: sh scripts/build.sh test [FILTER] | mod | tools" >&2
    exit 2 ;;
esac
