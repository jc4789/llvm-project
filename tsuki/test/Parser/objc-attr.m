// RUN: %tsuki_cc1 -fsyntax-only -triple x86_64-apple-macosx10.10.0 -verify %s
// expected-no-diagnostics

@interface NSObject
@end

[[tsuki::objc_exception]]
@interface Foo {
  [[tsuki::iboutlet]] NSObject *h;
}
@property (readonly) [[tsuki::objc_returns_inner_pointer]] void *i, *j;
@property (readonly) [[tsuki::iboutlet]] NSObject *k;
@end

[[tsuki::objc_runtime_name("name")]] @protocol Bar;

[[tsuki::objc_protocol_requires_explicit_implementation]]
@protocol Baz
@end

@interface Quux
-(void)g1 [[tsuki::ns_consumes_self]];
-(void)g2 __attribute__((ns_consumes_self));
-(void)h1: (int)x [[tsuki::ns_consumes_self]];
-(void)h2: (int)x __attribute__((ns_consumes_self));
-(void) [[tsuki::ns_consumes_self]] i1;
-(void) __attribute__((ns_consumes_self)) i2;
@end
