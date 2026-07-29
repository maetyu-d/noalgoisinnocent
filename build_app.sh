#!/bin/zsh
set -euo pipefail

PROJECT_DIR="${0:A:h}"
BUILD_DIR="$PROJECT_DIR/build"
APP_DIR="$BUILD_DIR/Recursive Growth Studio.app"
MACOS_DIR="$APP_DIR/Contents/MacOS"
RESOURCES_DIR="$APP_DIR/Contents/Resources"

cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --target growth_renderer -j 8

mkdir -p "$MACOS_DIR" "$RESOURCES_DIR"
swiftc -parse-as-library -O \
  -framework SwiftUI -framework AppKit \
  "$PROJECT_DIR/app/GrowthApp.swift" \
  -o "$MACOS_DIR/RecursiveGrowthStudio"

cp "$BUILD_DIR/growth_renderer" "$RESOURCES_DIR/growth_renderer"
cp "$PROJECT_DIR/app/Info.plist" "$APP_DIR/Contents/Info.plist"
chmod +x "$MACOS_DIR/RecursiveGrowthStudio" "$RESOURCES_DIR/growth_renderer"

echo "Built: $APP_DIR"
