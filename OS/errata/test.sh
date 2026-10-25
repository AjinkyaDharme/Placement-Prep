#!/bin/bash
OS_DIR="."
PARTS="all"

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

usage() {
    echo "Usage: $0 [parts]"
    echo "Example: $0 p1,p2"
    echo "Parts: p1, p2, p3, p4, p5, p6, all, none (default: all)"
    exit 1
}

if [ "$#" -gt 0 ]; then
    if [[ "$1" == "-h" || "$1" == "--help" ]]; then
        usage
    fi
    PARTS="$1"
fi

if [ "$PARTS" == "all" ]; then
    PARTS="p1,p2,p3,p4,p5,p6"
fi

if [ ! -d "$OS_DIR" ]; then
    echo "ERROR: Repository directory not found: $OS_DIR"
    exit 1
fi

OS_DIR="$(cd "$OS_DIR" && pwd)"

if [ ! -f "$OS_DIR/Makefile" ]; then
    echo "ERROR: Makefile not found in repository directory: $OS_DIR"
    exit 1
fi

SUBMIT_DIR="$SCRIPT_DIR/submit"
mkdir -p "$SUBMIT_DIR"
TARBALL_NAME="errata-lab-exam.tar.gz"
TARBALL_PATH="$SUBMIT_DIR/$TARBALL_NAME"

echo "Running make clean..."
make -C "$OS_DIR" clean > /tmp/xv6_initial_clean.log 2>&1

echo "Creating tarball..."
rm -f "$TARBALL_PATH"
TMP_FILE_LIST="$(mktemp)"
find "$OS_DIR" -maxdepth 1 -type f ! -name "$TARBALL_NAME" ! -name "*.tar.gz" -printf "%f\n" | sort > "$TMP_FILE_LIST"
tar -czf "$TARBALL_PATH" -C "$OS_DIR" -T "$TMP_FILE_LIST"
rm -f "$TMP_FILE_LIST"

echo "Tarball created at: $TARBALL_PATH"

if [ "$PARTS" == "none" ]; then
    echo "No parts specified. Skipping tests."
    exit 0
fi

cd "$SCRIPT_DIR"
"$SCRIPT_DIR/test/check_vis.sh" --parts "$PARTS" "$TARBALL_PATH"
