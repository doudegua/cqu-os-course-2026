#!/usr/bin/env bash
# Run after check.py. Keep the debugger local, with a separate VM for each lab.
set -euo pipefail
cd "$(dirname "$0")/.."
port=12349
for i in 1 4 8 10; do
    dir=out/lab$i
    elf=$dir/miniEuler.elf
    case $i in
        1) bp=main; extra=('x/s &out_str' 'p/x &__os_sys_sp_end');;
        4) bp=OsExcHandleFromLowElEntry; extra=('p/x excRegs->esr' 'p/x excRegs->xregs[22]' 'x/s excRegs->xregs[30]');;
        8) bp=main; extra=('x/2gx 0x40a00000' 'info registers SCTLR TTBR0_EL1');;
        10) bp=ShellTask; extra=('info registers SCTLR' 'x/wx 0x09000038');;
    esac
    test -s "$elf"
    bash tools/qemu.sh "$elf" -S -gdb tcp:127.0.0.1:$port >"$dir/debug.uart" 2>"$dir/debug.err" </dev/null &
    pid=$!
    trap 'kill "$pid" 2>/dev/null || true' EXIT
    sleep 1
    kill -0 "$pid"
    args=()
    for cmd in "${extra[@]}"; do args+=(-ex "$cmd"); done
    timeout 20 gdb-multiarch -q -nx -batch "$elf" \
      -ex "target remote 127.0.0.1:$port" -ex 'x/i $pc' \
      -ex "break $bp" -ex continue -ex 'info registers pc sp cpsr' \
      "${args[@]}" -ex detach | tee "$dir/gdb.txt"
    grep -q "Breakpoint 1, .*$bp" "$dir/gdb.txt"
    kill "$pid"
    wait "$pid" || true
    trap - EXIT
done
