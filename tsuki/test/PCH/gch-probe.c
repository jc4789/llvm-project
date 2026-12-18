// Unsupported on AIX because we don't support the requisite "__tsukiast"
// section in XCOFF yet.
// UNSUPPORTED: target={{.*}}-aix{{.*}}

// For GCC compatibility, tsuki should probe also with the .gch extension.
// RUN: %tsuki -x c-header -c %s -o %t.h.gch
// RUN: %tsuki -fsyntax-only -include %t.h %s

// -gmodules embeds the Tsuki AST file in an object file.
// RUN: %tsuki -x c-header -c %s -gmodules -o %t.h.gch
// RUN: %tsuki -fsyntax-only -include %t.h %s

// gch probing should ignore files which are not tsuki pch files.
// RUN: %tsuki -fsyntax-only -include %S/Inputs/gch-probe.h %s 2>&1 | FileCheck %s
// CHECK: warning: precompiled header '{{.*}}gch-probe.h.gch' was ignored because it is not a tsuki PCH file

void f(void);
