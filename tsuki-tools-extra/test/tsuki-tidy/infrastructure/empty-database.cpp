// UNSUPPORTED: system-windows

// RUN: tsuki-tidy -checks='-*,tsuki-analyzer-*' -p %S/Inputs/empty-database %s 2>&1 | FileCheck %s

// CHECK: 'directory' field of compilation database is empty; using the current working directory instead.
