#!/usr/bin/env bash
# Packages Chaos Carnival for Linux (x86_64) on a Linux PC with Unreal Engine 5.8 installed
# (Epic's Linux binary release or a source build). To package for Linux from a Windows PC,
# use package-linux-from-windows.bat instead. Unreal cannot build Linux executables from a Mac.
#
# Usage: scripts/package/package-linux.sh [Shipping|Development]   (default: Shipping)
# Set UE_ROOT to the engine folder (the one that contains Engine/). Default: ~/UnrealEngine
# Output: Packaged/<Config>/Linux/ChaosCarnival.sh
set -euo pipefail

CONFIG="${1:-Shipping}"
case "$CONFIG" in
	Shipping|Development) ;;
	*) echo "Unknown configuration '$CONFIG'. Use Shipping or Development." >&2; exit 1 ;;
esac

UE_ROOT="${UE_ROOT:-$HOME/UnrealEngine}"
PROJECT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
UAT="$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh"

if [[ ! -x "$UAT" ]]; then
	echo "Could not find $UAT. Set UE_ROOT to your Unreal Engine 5.8 folder." >&2
	exit 1
fi

"$UAT" BuildCookRun \
	-project="$PROJECT_DIR/ChaosCarnival.uproject" \
	-noP4 -utf8output \
	-platform=Linux -clientconfig="$CONFIG" \
	-build -cook -stage -pak -iostore -package \
	-archive -archivedirectory="$PROJECT_DIR/Packaged/$CONFIG"
