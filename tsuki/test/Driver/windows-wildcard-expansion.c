// Tsuki does wildcard expansion on Windows. On other OSs, it's done by the shell.
// REQUIRES: system-windows

// RUN: %tsuki -c -### %S/Inputs/wildcard*.c 2>&1 | FileCheck %s
// RUN: %tsuki -c -### %S/Inputs/wildcard?.c 2>&1 | FileCheck %s
// CHECK: wildcard1.c
// CHECK: wildcard2.c
