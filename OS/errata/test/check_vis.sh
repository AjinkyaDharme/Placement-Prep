#!/bin/bash

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
QEMU_TIMEOUT=3
RUN_DIR="$SCRIPT_DIR/run"
mkdir -p "$RUN_DIR"
rm -f "$RUN_DIR"/*.log "$RUN_DIR"/*.build.log

PARTS="all"
TARBALL=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --parts)
            shift
            PARTS=""
            while [ "$#" -gt 0 ] && [[ "$1" != -* ]] && [[ "$1" != *.tar.gz ]]; do
                [ -n "$PARTS" ] && PARTS="$PARTS "
                PARTS="${PARTS}${1}"
                shift
            done
            if [ -z "$PARTS" ]; then echo "Usage: $0 [--parts <parts>] <tarball>"; exit 1; fi
            ;;
        *)
            if [ -z "$TARBALL" ]; then
                TARBALL="$1"
                shift
            else
                echo "Usage: $0 [--parts <parts>] <tarball>"
                exit 1
            fi
            ;;
    esac
done

if [ -z "$TARBALL" ] || [ ! -f "$TARBALL" ]; then
    echo "Usage: $0 [--parts <parts>] <tarball>"
    echo "Result: ERROR"
    echo "Details: Tarball file not found: $TARBALL"
    exit 1
fi

TEMP_DIR=$(mktemp -d /tmp/labexam3_eval.XXXXXX)
tar -xzf "$TARBALL" -C "$TEMP_DIR"
TARGET_DIR=$(find "$TEMP_DIR" -maxdepth 2 -name Makefile -exec dirname {} \;)

if [ -z "$TARGET_DIR" ]; then 
    echo "[ERROR] Makefile not found in tarball"; 
    rm -rf "$TEMP_DIR"; exit 1; 
fi
ROOT_DIR="$(cd "$TARGET_DIR" && pwd)"

cp "$SCRIPT_DIR/../main.c" "$ROOT_DIR/main.c"

restore() {
    if [ -n "$TEMP_DIR" ] && [ -d "$TEMP_DIR" ]; then
        rm -rf "$TEMP_DIR"
    fi
}
trap restore EXIT

run_test() {
    local name="$1"
    local milestone_dir="$SCRIPT_DIR/$name"
    local init_src="$milestone_dir/init.c"
    local log_file="$RUN_DIR/$name.log"
    local build_log="$RUN_DIR/$name.build.log"

    echo ""
    echo "--- Testing Part: $name ---"

    if [ ! -d "$milestone_dir" ]; then
        echo "Result: ERROR"
        echo "Details: Part directory not found: $milestone_dir"
        return 1
    fi

    if [ ! -f "$init_src" ]; then
        echo "Result: ERROR"
        echo "Details: Init file not found: $init_src"
        return 1
    fi

    cp "$init_src" "$ROOT_DIR/init.c"
    cd "$ROOT_DIR" || return 1

    > "$log_file"
    > "$build_log"

    make clean > "$build_log" 2>&1
    if ! make xv6.img fs.img >> "$build_log" 2>&1; then
        echo "Result: BUILD FAILED"
        echo "Log file: $build_log"
        return 1
    fi

    local current_timeout="$QEMU_TIMEOUT"
    case "$name" in
        "p1") current_timeout=2 ;;
        "p2") current_timeout=2 ;;
        "p3") current_timeout=2 ;;
        "p4") current_timeout=3 ;;
        "p5") current_timeout=3 ;;
        "p6") current_timeout=3 ;;
    esac

    timeout --foreground "$current_timeout" qemu-system-i386 -nographic \
        -drive file=xv6.img,index=0,media=disk,format=raw \
        -drive file=fs.img,index=1,media=disk,format=raw \
        -smp 1 -m 512 > "$log_file" 2>&1

    local all_parts_match=1
    
    for pfile in "$milestone_dir"/*.out; do
        [ ! -f "$pfile" ] && continue
        
        local tag=""
        case "$(basename "$pfile")" in
            fn.out) tag="[fn]" ;;
            main.out) tag="[main]" ;;
        esac
        
        if [ ! -s "$pfile" ]; then
            if [ -n "$tag" ] && grep -qF "$tag" "$log_file"; then
                all_parts_match=0
                break
            fi
        else
            while IFS= read -r line || [ -n "$line" ]; do
                [ -z "$line" ] && continue
                line=$(echo "$line" | xargs echo)
                if ! grep -qF -- "$line" "$log_file"; then
                    all_parts_match=0
                    break 2
                fi
            done < "$pfile"
        fi
    done

    if grep -q "panic:" "$log_file"; then
        echo "Result: FAIL"
        echo "Log file: $log_file"
        return 1
    elif [ "$all_parts_match" -eq 1 ]; then
        echo "Result: PASS"
        echo "Log file: $log_file"
        return 0
    else
        echo "Result: FAIL"
        echo "Log file: $log_file"
        return 1
    fi
}

ALL_PARTS=$(find "$SCRIPT_DIR" -maxdepth 1 -type d -name "p*" -printf "%f\n" | sort)

if [ "$PARTS" == "all" ]; then
    PARTS_TO_RUN="$ALL_PARTS"
else
    PARTS_TO_RUN=""
    IFS=', ' read -ra ADDR <<< "$PARTS"
    for m in "${ADDR[@]}"; do
        m=$(echo "$m" | xargs)
        [ -z "$m" ] && continue
        PARTS_TO_RUN="$PARTS_TO_RUN $m"
    done
fi

pass=0
fail=0
total=0
for t in $PARTS_TO_RUN; do
    ((total++))
    if run_test "$t"; then ((pass++)); else ((fail++)); fi
done

echo ""
echo "--- Visible Test Summary ---"
echo "Passed: $pass / $total"
[ "$fail" -eq 0 ]