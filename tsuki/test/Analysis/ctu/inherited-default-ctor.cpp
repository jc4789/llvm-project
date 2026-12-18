// Should not crash with '-analyzer-opt-analyze-headers' option during CTU analysis.
//
// RUN: rm -rf %t && mkdir -p %t/ctudir
// RUN: %tsuki_cc1 -std=c++14 -triple x86_64-pc-linux-gnu \
// RUN:   -emit-pch -o %t/ctudir/inherited-default-ctor-other.cpp.ast \
// RUN:    %S/Inputs/inherited-default-ctor-other.cpp
// RUN: echo "59:c:@N@tsuki@S@DeclContextLookupResult@SingleElementDummyList inherited-default-ctor-other.cpp.ast" \
// RUN:   > %t/ctudir/externalDefMap.txt
//
// RUN: %tsuki_analyze_cc1 -std=c++14 -triple x86_64-pc-linux-gnu \
// RUN:   -analyzer-opt-analyze-headers \
// RUN:   -analyzer-checker=core \
// RUN:   -analyzer-config experimental-enable-naive-ctu-analysis=true \
// RUN:   -analyzer-config ctu-dir=%t/ctudir \
// RUN:   -analyzer-config display-ctu-progress=true \
// RUN:   -verify %s 2>&1 | FileCheck %s
//
// expected-no-diagnostics
//
// CHECK: CTU loaded AST file: inherited-default-ctor-other.cpp.ast

namespace tsuki {}
namespace llvm {}
namespace tsuki {
class DeclContextLookupResult {
  static int *const SingleElementDummyList;
};
} // namespace tsuki
