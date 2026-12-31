#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUNDLE_SRC="$SCRIPT_DIR/SendToKeynote.bundle"
AC_VER="27"
if [ -f "$SCRIPT_DIR/ac_version.txt" ]; then
  AC_VER="$(tr -d ' \t\r\n' < "$SCRIPT_DIR/ac_version.txt")"
fi

echo ""
echo "  Send to Keynote - Archicad ${AC_VER} Installer (Mac)"
echo "  -------------------------------------------------"
echo ""

if [ ! -d "$BUNDLE_SRC" ]; then
  echo "Error: SendToKeynote.bundle not found next to this installer."
  read -p "Press Enter to close..."
  exit 1
fi

# Remind the user to quit Archicad if it is currently running
if pgrep -if "Archicad ${AC_VER}" >/dev/null 2>&1; then
  echo "Archicad ${AC_VER} is currently open."
  echo "Please quit Archicad ${AC_VER} (Cmd + Q), then press Enter to continue..."
  read -r _
fi

# Standard Archicad Add-Ons folder candidates
CANDIDATES=(
  "/Applications/GRAPHISOFT/Archicad ${AC_VER}/Add-Ons"
  "/Applications/Graphisoft/Archicad ${AC_VER}/Add-Ons"
  "/Applications/GRAPHISOFT/ARCHICAD ${AC_VER}/Add-Ons"
  "$HOME/Applications/GRAPHISOFT/Archicad ${AC_VER}/Add-Ons"
  "$HOME/Applications/Graphisoft/Archicad ${AC_VER}/Add-Ons"
  "$HOME/Applications/GRAPHISOFT/ARCHICAD ${AC_VER}/Add-Ons"
)

echo "Removing any older SendToKeynote.bundle..."
for OLD_DIR in "${CANDIDATES[@]}"; do
  if [ -d "$OLD_DIR/SendToKeynote.bundle" ]; then
    echo "  Removed: $OLD_DIR/SendToKeynote.bundle"
    rm -rf "$OLD_DIR/SendToKeynote.bundle"
  fi
done

TARGET_DIR=""
for CANDIDATE in "${CANDIDATES[@]}"; do
  if [ -d "$CANDIDATE" ]; then
    TARGET_DIR="$CANDIDATE"
    break
  fi
done

if [ -z "$TARGET_DIR" ]; then
  echo "Could not find Archicad ${AC_VER} Add-Ons folder automatically."
  echo "Please select your Archicad ${AC_VER} Add-Ons folder in the popup..."
  TARGET_DIR=$(osascript -e "POSIX path of (choose folder with prompt \"Select your Archicad ${AC_VER} Add-Ons folder:\")" 2>/dev/null || true)
  TARGET_DIR="${TARGET_DIR%/}"
  if [ -n "$TARGET_DIR" ] && [ -d "$TARGET_DIR/SendToKeynote.bundle" ]; then
    echo "  Removed: $TARGET_DIR/SendToKeynote.bundle"
    rm -rf "$TARGET_DIR/SendToKeynote.bundle"
  fi
fi

if [ -z "$TARGET_DIR" ] || [ ! -d "$TARGET_DIR" ]; then
  echo "Installation cancelled (Add-Ons folder not selected)."
  read -p "Press Enter to close..."
  exit 1
fi

echo "Clearing macOS security flags..."
xattr -cr "$BUNDLE_SRC" 2>/dev/null || true

echo "Installing to: $TARGET_DIR/SendToKeynote.bundle"
cp -R "$BUNDLE_SRC" "$TARGET_DIR/SendToKeynote.bundle"
xattr -cr "$TARGET_DIR/SendToKeynote.bundle" 2>/dev/null || true
chmod +x "$TARGET_DIR/SendToKeynote.bundle/Contents/MacOS/SendToKeynote" 2>/dev/null || true
codesign --force --deep --sign - "$TARGET_DIR/SendToKeynote.bundle" 2>/dev/null || true

echo ""
echo "Done! Reopen Archicad ${AC_VER}."
if [ "$AC_VER" = "25" ]; then
  echo "Create a Publisher Set named 'Keynote' (PDF format), then click Options -> Send to Keynote..."
else
  echo "In Publisher, pick a folder of layouts, set Format to 'Keynote' or 'PowerPoint', and click Publish."
fi
echo ""
read -p "Press Enter to close..."
