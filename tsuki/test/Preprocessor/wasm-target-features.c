// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -matomics \
// RUN:   | FileCheck %s -check-prefix=ATOMICS
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -matomics \
// RUN:   | FileCheck %s -check-prefix=ATOMICS
//
// ATOMICS: #define __wasm_atomics__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -pthread \
// RUN:   | FileCheck %s -check-prefix=PTHREAD
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -pthread \
// RUN:   | FileCheck %s -check-prefix=PTHREAD
//
// PTHREAD: #define __wasm_atomics__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mbulk-memory \
// RUN:   | FileCheck %s -check-prefix=BULK-MEMORY
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mbulk-memory \
// RUN:   | FileCheck %s -check-prefix=BULK-MEMORY
//
// BULK-MEMORY: #define __wasm_bulk_memory__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mexception-handling \
// RUN:   | FileCheck %s -check-prefix=EXCEPTION-HANDLING
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mexception-handling \
// RUN:   | FileCheck %s -check-prefix=EXCEPTION-HANDLING
//
// EXCEPTION-HANDLING: #define __wasm_exception_handling__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mextended-const \
// RUN:   | FileCheck %s -check-prefix=EXTENDED-CONST
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mextended-const \
// RUN:   | FileCheck %s -check-prefix=EXTENDED-CONST
//
// EXTENDED-CONST: #define __wasm_extended_const__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mfp16 \
// RUN:   | FileCheck %s -check-prefix=FP16
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mfp16 \
// RUN:   | FileCheck %s -check-prefix=FP16
//
// FP16: #define __wasm_fp16__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mgc \
// RUN:   | FileCheck %s -check-prefix=GC
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mgc \
// RUN:   | FileCheck %s -check-prefix=GC
//
// GC: #define __wasm_gc__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mmultimemory \
// RUN:   | FileCheck %s -check-prefix=MULTIMEMORY
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mmultimemory \
// RUN:   | FileCheck %s -check-prefix=MULTIMEMORY
//
// MULTIMEMORY: #define __wasm_multimemory__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mmultivalue \
// RUN:   | FileCheck %s -check-prefix=MULTIVALUE
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mmultivalue \
// RUN:   | FileCheck %s -check-prefix=MULTIVALUE
//
// MULTIVALUE: #define __wasm_multivalue__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mmutable-globals \
// RUN:   | FileCheck %s -check-prefix=MUTABLE-GLOBALS
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mmutable-globals \
// RUN:   | FileCheck %s -check-prefix=MUTABLE-GLOBALS
//
// MUTABLE-GLOBALS: #define __wasm_mutable_globals__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mnontrapping-fptoint \
// RUN:   | FileCheck %s -check-prefix=NONTRAPPING-FPTOINT
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mnontrapping-fptoint \
// RUN:   | FileCheck %s -check-prefix=NONTRAPPING-FPTOINT
//
// NONTRAPPING-FPTOINT: #define __wasm_nontrapping_fptoint__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mreference-types \
// RUN:   | FileCheck %s -check-prefix=REFERENCE-TYPES
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mreference-types \
// RUN:   | FileCheck %s -check-prefix=REFERENCE-TYPES
//
// REFERENCE-TYPES: #define __wasm_reference_types__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mrelaxed-atomics \
// RUN:   | FileCheck %s -check-prefix=RELAXED-ATOMICS
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mrelaxed-atomics \
// RUN:   | FileCheck %s -check-prefix=RELAXED-ATOMICS
//
// RELAXED-ATOMICS: #define __wasm_relaxed_atomics__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mrelaxed-simd \
// RUN:   | FileCheck %s -check-prefix=RELAXED-SIMD
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mrelaxed-simd \
// RUN:   | FileCheck %s -check-prefix=RELAXED-SIMD
//
// RELAXED-SIMD: #define __wasm_relaxed_simd__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -msign-ext \
// RUN:   | FileCheck %s -check-prefix=SIGN-EXT
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -msign-ext \
// RUN:   | FileCheck %s -check-prefix=SIGN-EXT
//
// SIGN-EXT: #define __wasm_sign_ext__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -msimd128 \
// RUN:   | FileCheck %s -check-prefix=SIMD128
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -msimd128 \
// RUN:   | FileCheck %s -check-prefix=SIMD128
//
// SIMD128: #define __wasm_simd128__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mtail-call \
// RUN:   | FileCheck %s -check-prefix=TAIL-CALL
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mtail-call \
// RUN:   | FileCheck %s -check-prefix=TAIL-CALL
//
// TAIL-CALL: #define __wasm_tail_call__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mwide-arithmetic \
// RUN:   | FileCheck %s -check-prefix=WIDE-ARITHMETIC
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mwide-arithmetic \
// RUN:   | FileCheck %s -check-prefix=WIDE-ARITHMETIC
//
// WIDE-ARITHMETIC: #define __wasm_wide_arithmetic__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mcpu=mvp \
// RUN:   | FileCheck %s -check-prefix=MVP
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mcpu=mvp \
// RUN:   | FileCheck %s -check-prefix=MVP
//
// MVP-NOT: #define __wasm_atomics__ 1{{$}}
// MVP-NOT: #define __wasm_bulk_memory__ 1{{$}}
// MVP-NOT: #define __wasm_exception_handling__ 1{{$}}
// MVP-NOT: #define __wasm_extended_const__ 1{{$}}
// MVP-NOT: #define __wasm_fp16__ 1{{$}}
// MVP-NOT: #define __wasm_gc__ 1{{$}}
// MVP-NOT: #define __wasm_multimemory__ 1{{$}}
// MVP-NOT: #define __wasm_multivalue__ 1{{$}}
// MVP-NOT: #define __wasm_mutable_globals__ 1{{$}}
// MVP-NOT: #define __wasm_nontrapping_fptoint__ 1{{$}}
// MVP-NOT: #define __wasm_reference_types__ 1{{$}}
// MVP-NOT: #define __wasm_relaxed_atomics__ 1{{$}}
// MVP-NOT: #define __wasm_relaxed_simd__ 1{{$}}
// MVP-NOT: #define __wasm_sign_ext__ 1{{$}}
// MVP-NOT: #define __wasm_simd128__ 1{{$}}
// MVP-NOT: #define __wasm_tail_call__ 1{{$}}
// MVP-NOT: #define __wasm_wide_arithmetic__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mcpu=generic \
// RUN:   | FileCheck %s -check-prefix=GENERIC-INCLUDE
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mcpu=generic \
// RUN:   | FileCheck %s -check-prefix=GENERIC-INCLUDE
//
// GENERIC-INCLUDE-DAG: #define __wasm_bulk_memory__ 1{{$}}
// GENERIC-INCLUDE-DAG: #define __wasm_multivalue__ 1{{$}}
// GENERIC-INCLUDE-DAG: #define __wasm_mutable_globals__ 1{{$}}
// GENERIC-INCLUDE-DAG: #define __wasm_nontrapping_fptoint__ 1{{$}}
// GENERIC-INCLUDE-DAG: #define __wasm_reference_types__ 1{{$}}
// GENERIC-INCLUDE-DAG: #define __wasm_sign_ext__ 1{{$}}
//
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mcpu=generic \
// RUN:   | FileCheck %s -check-prefix=GENERIC
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mcpu=generic \
// RUN:   | FileCheck %s -check-prefix=GENERIC
//
// GENERIC-NOT: #define __wasm_atomics__ 1{{$}}
// GENERIC-NOT: #define __wasm_exception_handling__ 1{{$}}
// GENERIC-NOT: #define __wasm_extended_const__ 1{{$}}
// GENERIC-NOT: #define __wasm__fp16__ 1{{$}}
// GENERIC-NOT: #define __wasm_gc__ 1{{$}}
// GENERIC-NOT: #define __wasm_multimemory__ 1{{$}}
// GENERIC-NOT: #define __wasm_relaxed_atomics__ 1{{$}}
// GENERIC-NOT: #define __wasm_relaxed_simd__ 1{{$}}
// GENERIC-NOT: #define __wasm_simd128__ 1{{$}}
// GENERIC-NOT: #define __wasm_tail_call__ 1{{$}}
// GENERIC-NOT: #define __wasm_wide_arithmetic__ 1{{$}}
// GENERIC-NOT: #define __wasm_libcall_thread_context__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mcpu=bleeding-edge \
// RUN:   | FileCheck %s -check-prefix=BLEEDING-EDGE-INCLUDE
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mcpu=bleeding-edge \
// RUN:   | FileCheck %s -check-prefix=BLEEDING-EDGE-INCLUDE
//
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_atomics__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_bulk_memory__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_exception_handling__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_extended_const__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_fp16__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_gc__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_multimemory__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_multivalue__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_mutable_globals__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_nontrapping_fptoint__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_reference_types__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_relaxed_atomics__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_relaxed_simd__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_sign_ext__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_simd128__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_tail_call__ 1{{$}}
// BLEEDING-EDGE-INCLUDE-DAG: #define __wasm_wide_arithmetic__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-unknown-unknown -mcpu=bleeding-edge -mno-simd128 \
// RUN:   | FileCheck %s -check-prefix=BLEEDING-EDGE-NO-SIMD128
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-unknown-unknown -mcpu=bleeding-edge -mno-simd128 \
// RUN:   | FileCheck %s -check-prefix=BLEEDING-EDGE-NO-SIMD128
//
// BLEEDING-EDGE-NO-SIMD128-NOT: #define __wasm_simd128__ 1{{$}}

// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm32-wasip3 \
// RUN:   | FileCheck %s -check-prefix=LIBCALL-THREAD-CONTEXT
// RUN: %tsuki -E -dM %s -o - 2>&1 \
// RUN:     -target wasm64-wasip3 \
// RUN:   | FileCheck %s -check-prefix=LIBCALL-THREAD-CONTEXT

// LIBCALL-THREAD-CONTEXT: #define __wasm_libcall_thread_context__ 1{{$}}
