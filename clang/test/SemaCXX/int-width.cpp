// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c++23 -fsyntax-only -Wint-width-wrap -verify %s

typedef __UINT32_TYPE__ uint32_t;
typedef __UINT64_TYPE__ uint64_t;
struct Pair { uint32_t A, B; };
template <typename T> struct Box { Box(decltype(nullptr)); };

template <typename T> void parenthesized() { Box<T> B(nullptr); }

template <typename T> uint32_t mix(T X, uint32_t Y) {
  Pair P{Y, static_cast<uint32_t>(X)};
  uint32_t Z = (Y * 0x9E3779B1u) >> 20; // expected-warning 1+{{右シフト}}
  return Z ^ P.A ^ ((X * 0x9E3779B1u) >> 20); // expected-warning {{右シフト}}
}
uint32_t a = mix<uint32_t>(1, 2); // expected-note {{in instantiation}}
uint32_t b = mix<uint64_t>(1, 2); // expected-note {{in instantiation}}
