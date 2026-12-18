// RUN: %tsuki_cc1 %s -triple %itanium_abi_triple -O1 -disable-llvm-passes -emit-llvm -o - | FileCheck %s

// Test the attributes for the lambda function contains 'optnone' as result of
// the _Pragma("tsuki optimize off").

_Pragma("tsuki optimize off")

void foo(int p) {
  auto lambda = [&p]() { ++p; };
  lambda();
  // CHECK: define {{.*}} @"_ZZ3fooiENK3$_0clEv"({{.*}}) #[[LAMBDA_ATR:[0-9]+]]
}

_Pragma("tsuki optimize on")

// CHECK: attributes #[[LAMBDA_ATR]] = { {{.*}} optnone {{.*}} }