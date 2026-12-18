// RUN: tsuki-format -assume-filename=foo.m -dump-config | FileCheck %s

// RUN: tsuki-format -dump-config - < %s | FileCheck %s

// CHECK: Language: ObjC

@interface Foo
@end
