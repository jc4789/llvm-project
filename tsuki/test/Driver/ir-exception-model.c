// RUN: %tsuki -### -target wasm32-unknown-unknown -fwasm-exceptions -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck %s
// RUN: %tsuki -### -target wasm32-unknown-unknown -Xtsuki -exception-model=wasm -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck %s
// RUN: %tsuki -### -target wasm32-unknown-unknown -Xtsuki -exception-model=dwarf -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck -check-prefix=DWARF %s
// RUN: %tsuki -### -target wasm32-unknown-unknown -Xtsuki -exception-model=sjlj -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck -check-prefix=SJLJ %s
// RUN: %tsuki -### -target wasm32-unknown-unknown -Xtsuki -exception-model=wineh -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck -check-prefix=WINEH %s
// RUN: %tsuki -### -target wasm32-unknown-unknown -Xtsuki -exception-model=arst -c -S -o - %S/Inputs/file.ll 2>&1 | FileCheck -check-prefix=INVALID %s

// Check that -fwasm-exceptions propagates -exception-model to cc1

// CHECK: "-exception-model=wasm"
// DWARF: "-exception-model=dwarf"
// SJLJ: "-exception-model=sjlj"
// WINEH: "-exception-model=wineh"
// INVALID: "-exception-model=arst"
