// 名前を挙げた警告は、--warnings=none より優先する。
// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -w -verify=none %s
// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -w -Wint-width-wrap -verify=named %s
// none-no-diagnostics

typedef __UINT32_TYPE__ uint32_t;

uint32_t hash(uint32_t x) {
  return (x * 0x1e35a7bdu) >> 20; // named-warning {{右シフト}}
}
