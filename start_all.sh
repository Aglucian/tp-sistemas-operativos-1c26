#!/bin/bash

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [ $# -lt 1 ]; then
    echo "Usage: $0 <auto_config_file>"
    exit 1
fi

AUTO_CONFIG="$1"

if [ ! -f "$AUTO_CONFIG" ]; then
    echo "Error: Config file '$AUTO_CONFIG' not found"
    exit 1
fi

source "$AUTO_CONFIG"

MODULES_ORDER=(
    "kernel_memory"
    "kernel_scheduler"
    "memory_stick_0"
    "memory_stick_1"
    "memory_stick_2"
    "memory_stick_3"
    "swap"
    "io_0"
    "io_1"
    "io_2"
    "cpu_0"
    "cpu_1"
    "cpu_2"
    "cpu_3"
)

get_modname() {
    local module="$1"
    case "$module" in
        kernel_memory)    echo "kernel_memory" ;;
        kernel_scheduler) echo "kernel_scheduler" ;;
        swap)             echo "swap" ;;
        utils)            echo "utils" ;;
        io_*)             echo "io" ;;
        cpu_*)            echo "cpu" ;;
        memory_stick_*)   echo "memory_stick" ;;
        *)                echo "$module" ;;
    esac
}

compile_all() {
    echo "=== Compiling all modules ==="
    for module in utils kernel_memory kernel_scheduler memory_stick swap io cpu; do
        if [ -d "$SCRIPT_DIR/$module" ]; then
            echo "--- Compiling $module ---"
            cd "$SCRIPT_DIR/$module"
            make clean > /dev/null 2>&1 || true
            make all
        fi
    done
    cd "$SCRIPT_DIR"
}

start_in_xterm() {
    local module="$1"
    local modname=$(get_modname "$module")
    local title="TP - $module"

    local config_var="${module}_CONFIG"
    local config_file="${!config_var}"
    local arg2_var="${module}_ARG2"
    local arg2="${!arg2_var}"
    local arg3_var="${module}_ARG3"
    local arg3="${!arg3_var}"

    if [ -z "$config_file" ]; then
        echo "Skipping $module (no config)"
        return 0
    fi

    if [ "$config_file" = "0" ]; then
        echo "Skipping $module (disabled)"
        return 0
    fi

    if [ ! -f "$config_file" ]; then
        echo "Warning: Config file '$config_file' for $module not found, skipping"
        return 0
    fi

    local cmd="./bin/$modname \"$config_file\""
    if [ "$modname" = "memory_stick" ]; then
        cmd="./bin/$modname \"$config_file\" \"$arg2\" \"$arg3\""
    elif [ -n "$arg2" ]; then
        cmd="./bin/$modname \"$config_file\" \"$arg2\""
    fi

    echo "Starting $module in new xterm window..."

    rm -f /tmp/tp_${module}.pid

    xterm -T "$title" -e "bash -c 'cd \"$SCRIPT_DIR/$modname\"; echo \"=== $module ===\"; echo \"Command: $cmd\"; echo \"\"; $cmd; echo \"\"; echo \"[Process finished - close this window]\"; read -p \"Press Enter to close...\"'" &
    local xterm_pid=$!
    echo $xterm_pid > /tmp/tp_${module}.xterm_pid
    sleep 0.5
    echo "$module launched (xterm PID: $xterm_pid)"
}

cleanup() {
    echo ""
    echo "=== Cleaning up (Ctrl+C pressed) ==="
    for module in "${MODULES_ORDER[@]}"; do
        if [ -f /tmp/tp_${module}.xterm_pid ]; then
            local xterm_pid=$(cat /tmp/tp_${module}.xterm_pid)
            if ps -p "$xterm_pid" > /dev/null 2>&1; then
                echo "Closing xterm for $module (PID: $xterm_pid)..."
                kill "$xterm_pid" 2>/dev/null || true
            fi
            rm -f /tmp/tp_${module}.xterm_pid
        fi
    done
    sleep 2
    pkill -9 -f "bin/kernel_memory" 2>/dev/null || true
    pkill -9 -f "bin/memory_stick" 2>/dev/null || true
    pkill -9 -f "bin/cpu" 2>/dev/null || true
    pkill -9 -f "bin/kernel_scheduler" 2>/dev/null || true
    pkill -9 -f "bin/swap" 2>/dev/null || true
    pkill -9 -f "bin/io" 2>/dev/null || true
    echo "Cleanup complete"
    exit 0
}

trap cleanup INT TERM
trap '' EXIT

echo "=========================================="
echo "     Starting TP Modules in xterm"
echo "=========================================="

compile_all

echo ""
echo "=========================================="
echo "     Launching modules in xterm windows"
echo "=========================================="

for module in "${MODULES_ORDER[@]}"; do
    start_in_xterm "$module"
    sleep 0.5
done

echo ""
echo "=========================================="
echo "     All modules launched"
echo "=========================================="
echo ""
echo "Each module opened in its own xterm window."
echo "Close the windows manually, or press Ctrl+C here to kill all."
echo ""

wait
