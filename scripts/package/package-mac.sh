#!/usr/bin/env bash
# Packages Chaos Carnival for macOS. Run on a Mac with Unreal Engine 5.8 and Xcode installed.
#
# Usage: scripts/package/package-mac.sh [Shipping|Development]   (default: Shipping)
# Set UE_ROOT if the engine is not in the default Epic Games Launcher location.
# Output: Packaged/<Config>/Mac/ChaosCarnival.app
set -euo pipefail

CONFIG="${1:-Shipping}"
case "$CONFIG" in
	Shipping|Development) ;;
	*) echo "Unknown configuration '$CONFIG'. Use Shipping or Development." >&2; exit 1 ;;
esac

UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
PROJECT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
UAT="$UE_ROOT/Engine/Build/BatchFiles/RunUAT.sh"

if [[ ! -x "$UAT" ]]; then
	echo "Could not find $UAT. Set UE_ROOT to your Unreal Engine 5.8 folder." >&2
	exit 1
fi

"$UAT" BuildCookRun \
	-project="$PROJECT_DIR/ChaosCarnival.uproject" \
	-noP4 -utf8output \
	-platform=Mac -clientconfig="$CONFIG" \
	-build -cook -stage -pak -iostore -package \
	-archive -archivedirectory="$PROJECT_DIR/Packaged/$CONFIG"
