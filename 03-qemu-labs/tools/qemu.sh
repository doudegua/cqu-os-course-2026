#!/usr/bin/env bash
set -eu
elf=$1
shift
exec qemu-system-aarch64 -machine virt,gic-version=3 -cpu cortex-a53 -smp 1 -m 256M \
    -display none -serial stdio -monitor none -nic none -kernel "$elf" "$@"
