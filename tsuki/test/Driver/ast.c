// RUN: %tsuki -target i386-unknown-unknown -ccc-print-phases -emit-ast %s 2> %t
// RUN: echo 'END' >> %t
// RUN: FileCheck -check-prefix EMIT-AST-PHASES -input-file %t %s

// EMIT-AST-PHASES: 0: input,
// EMIT-AST-PHASES: , c
// EMIT-AST-PHASES: 1: preprocessor, {0}, cpp-output
// EMIT-AST-PHASES: 2: compiler, {1}, ast
// EMIT-AST-PHASES-NOT: 3:
// EMIT-AST-PHASES: END

// RUN: touch %t.ast
// RUN: %tsuki -target i386-unknown-unknown -ccc-print-phases -c %t.ast 2> %t
// RUN: echo 'END' >> %t
// RUN: FileCheck -check-prefix COMPILE-AST-PHASES -input-file %t %s

// COMPILE-AST-PHASES: 0: input,
// COMPILE-AST-PHASES: , ast
// COMPILE-AST-PHASES: 1: compiler, {0}, ir
// COMPILE-AST-PHASES: 2: backend, {1}, assembler
// COMPILE-AST-PHASES: 3: assembler, {2}, object
// COMPILE-AST-PHASES-NOT: 4:
// COMPILE-AST-PHASES: END

// FIXME: There is a problem with compiling AST's in that the input language is
// not available for use by other tools (for example, to automatically add
// -lstdc++). We may need -x [objective-]c++-ast and all that goodness. :(

// Also check tsuki-cl since the driver is slightly different
// RUN: %tsuki_cl -ccc-print-phases -emit-ast -- %s 2> %t
// RUN: echo 'END' >> %t
// RUN: FileCheck -check-prefix EMIT-AST-PHASES-TSUKICL -input-file %t %s

// EMIT-AST-PHASES-TSUKICL: 0: input,
// EMIT-AST-PHASES-TSUKICL: , c
// EMIT-AST-PHASES-TSUKICL: 1: preprocessor, {0}, cpp-output
// EMIT-AST-PHASES-TSUKICL: 2: compiler, {1}, ast
// EMIT-AST-PHASES-TSUKICL-NOT: 3:
// EMIT-AST-PHASES-TSUKICL: END
