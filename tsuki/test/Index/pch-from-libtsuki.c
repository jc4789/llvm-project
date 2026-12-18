// Check that tsuki can use a PCH created from libtsuki.

// https://PR46644
// XFAIL: target=arm64-apple-{{.*}}

// This test doesn't use -fdisable-module-hash and hence requires that
// CompilerInvocation::computeContextHash() computes exactly the same hash
// for c-index-test and tsuki, which in turn requires that the both use
// exactly the same resource-dir, even without calling realpath() on it:
// - a/../b/ and b/ are not considered the same
// - on Windows, c:\ and C:\ (only different in case) are not the same

// RUN: rm -rf %t.mcp %t.h.pch
// RUN: %tsuki_cc1 -fsyntax-only %s -verify
// RUN: c-index-test -write-pch %t.h.pch %s -fmodules -fmodules-cache-path=%t.mcp -Xtsuki -triple -Xtsuki x86_64-apple-darwin
// RUN: %tsuki -fsyntax-only -include %t.h %s -Xtsuki -verify -fmodules -fmodules-cache-path=%t.mcp -Xtsuki -detailed-preprocessing-record -Xtsuki -triple -Xtsuki x86_64-apple-darwin -Xtsuki -fallow-pch-with-compiler-errors
// RUN: %tsuki -x c-header %s -o %t.tsuki.h.pch -fmodules -fmodules-cache-path=%t.mcp -Xtsuki -detailed-preprocessing-record -Xtsuki -triple -Xtsuki x86_64-apple-darwin -Xtsuki -fallow-pch-with-compiler-errors -Xtsuki -verify
// RUN: c-index-test -test-load-source local %s -include %t.tsuki.h -fmodules -fmodules-cache-path=%t.mcp -Xtsuki -triple -Xtsuki x86_64-apple-darwin | FileCheck %s

// FIXME: Still fails on at least some linux boxen.
// REQUIRES: system-darwin && target={{.*}}-{{darwin|macos}}{{.*}}

#ifndef HEADER
#define HEADER

void some_function(undeclared_type p); // expected-error{{unknown type name}}

struct S { int x; };

#else
// expected-no-diagnostics

void test(struct S *s) {
  // CHECK: [[@LINE+1]]:6: MemberRefExpr=x:[[@LINE-6]]:16
  s->x = 0;
}

#endif
