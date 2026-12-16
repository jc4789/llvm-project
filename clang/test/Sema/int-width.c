// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -Wint-width-wrap -verify=wrap %s
// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -Wno-int-width-wrap -Wint-width-wrap-plain -verify=plain %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c23 -fsyntax-only -Wint-width -verify=none %s
// none-no-diagnostics

typedef __UINT32_TYPE__ uint32_t;
typedef __INT32_TYPE__ int32_t;
typedef __UINT8_TYPE__ uint8_t;
typedef __UINT64_TYPE__ uint64_t;

extern uint32_t table[];

uint32_t hash_fixed(uint32_t x, int bits) {
  return (x * 0x1e35a7bdu) >> (32 - bits); // wrap-warning {{右シフト}}
}
uint32_t hash_plain(unsigned x, int bits) {
  return (0x1e35a7bd * x) >> (32 - bits); // plain-warning {{右シフト}}
}
uint32_t hash_truncated(uint32_t x, int bits) {
  return (uint32_t)(x * 0x1e35a7bdu) >> (32 - bits);
}
uint32_t hash_indexed(uint32_t x) {
  return table[x * 0x1e35a7bdu]; // wrap-warning {{番地の計算}}
}

// 片側だけが 32 bit と宣言されている byte の入れ替えの比較。
int swapped(unsigned v, uint32_t expected) {
  return ((v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) |
          (v << 24)) == expected; // plain-warning {{比較}}
}
// 両側とも幅を言わなければ、どちらも int の幅で計算する。
int same(unsigned a, unsigned b) { return ~a == b; }

uint32_t rotate(uint32_t a, uint32_t b) {
  return ((a + b) << 7) | ((a + b) >> 25); // wrap-warning {{右シフト}}
}
uint32_t rotate_one(uint32_t a) { return a << 7 | a >> 25; }
uint32_t average(uint32_t a, uint32_t b) { return (a + b) >> 1; }

int overflows(uint32_t a, uint32_t b) {
  return a + b < a; // wrap-warning {{比較}}
}
int fits(uint32_t a, uint32_t b, uint32_t limit) { return a + b < limit; }

int digit(uint32_t c) {
  return c - '0' < 10; // wrap-warning {{比較}}
}
int digit_unsigned(uint32_t c) { return c - '0' < 10u; }
int digit_truncated(uint32_t c) { return (uint32_t)(c - '0') < 10; }

int complement(uint32_t a, uint32_t b) {
  return ~a == b; // wrap-warning {{比較}}
}
int complement_masked(uint32_t a, uint32_t b) { return (~a & b) == b; }

int32_t extend(int32_t x) {
  return (x << 24) >> 24; // wrap-warning {{右シフト}}
}
uint32_t sign(int32_t x) {
  return (unsigned)x >> 31; // wrap-warning {{右シフト}}
}
uint32_t bytes(const uint8_t *p) {
  return (p[0] | p[1] << 8 | p[2] << 16) >> 3;
}

int low(uint32_t x, int n) {
  if (x << n && n) // wrap-warning {{真偽}}
    return 1;
  return !(~x); // wrap-warning {{真偽}}
}
float unit(uint32_t x) {
  return (x * 0x9E3779B1u) * 0x1p-32f; // wrap-warning {{浮動小数}}
}

uint64_t wide(uint64_t x, uint32_t y) { return (x << 24) >> 3 | y; }
// シフトした後に残すのが元の 32 bit の中だけなら、上の bit は見えない。
uint32_t field(uint32_t x) { return (~x >> 16) & 0xFFFF; }
uint8_t top(uint32_t x) { return (uint8_t)((x * 0x1e35a7bdu) >> 24); }
uint32_t wide_field(uint32_t x) {
  return (~x >> 16) & 0x1FFFF; // wrap-warning {{右シフト}}
}
