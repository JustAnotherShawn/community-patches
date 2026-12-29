#!/bin/bash
# Export a fresh Jolt tree and apply a prefix of the patch series.
set -euo pipefail
if [[ $# -ne 3 ]]; then
    echo "Usage: bash prepare.sh LOCAL_JOLT_REPO NEW_DIRECTORY stock|proposal|core|full" >&2
    exit 2
fi
kit=$(cd "$(dirname "$0")" && pwd)
pin=bd5911a095b58335f9774da7184e71af47b2545d
repo=$1
tree=$2
case $3 in
    stock|proposal|core|full) ;;
    *) echo 'Choose stock, proposal, core or full.' >&2; exit 2 ;;
esac
git -C "$repo" cat-file -e "$pin^{commit}"
mkdir "$tree"
git -C "$repo" archive "$pin" | tar -xf - -C "$tree"
apply_file() {
    (cd "$tree" && git apply --whitespace=error "$kit/patches/$1")
}
if [[ $3 != stock ]]; then apply_file 01-2308-source.patch; fi
if [[ $3 == core || $3 == full ]]; then apply_file 02-contact-and-cast-fixes.patch; fi
if [[ $3 == full ]]; then apply_file 03-optional-rays.patch; fi
