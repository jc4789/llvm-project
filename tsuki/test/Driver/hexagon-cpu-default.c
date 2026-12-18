// CHECK: "-target-cpu" "hexagonv68"

// RUN: %tsuki -c %s -### --target=hexagon-unknown-elf \
// RUN:  2>&1 | FileCheck  %s
