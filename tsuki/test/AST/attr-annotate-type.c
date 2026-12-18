// RUN: %tsuki_cc1 %s -ast-dump | FileCheck %s

// Verify that we print the [[tsuki::annotate_type]] attribute.
// FIXME: The arguments are currently not printed -- see also comments in
// TypePrinter.cpp.

// Need to escape the `[[` as a regex to avoid it being interpreted as a
// substitution block.
// CHECK: VarDecl {{.*}} x1 'int {{\[\[}}tsuki::annotate_type(...){{]]}}':'int'
int [[tsuki::annotate_type("bar")]] x1;
// CHECK: VarDecl {{.*}} x2 'int * {{\[\[}}tsuki::annotate_type(...){{]]}}':'int *'
int *[[tsuki::annotate_type("bar")]] x2;
