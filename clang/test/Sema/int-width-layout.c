// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-unknown-nocturne -std=c23 -fsyntax-only -Wint-width-layout-loose -verify=expected,loose %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c23 -fsyntax-only -Wint-width-layout -Wint-width-layout-loose -verify=none %s
// none-no-diagnostics

typedef __UINT32_TYPE__ uint32_t;
typedef __UINT8_TYPE__ uint8_t;
typedef __UINT64_TYPE__ uint64_t;
void *memcpy(void *, const void *, __SIZE_TYPE__);
void *malloc(__SIZE_TYPE__);

union Plain {
  float F;
  unsigned U; // loose-warning {{union}}
};
union Fixed { float F; uint32_t U; };
union Wide { uint64_t L; unsigned U; };

void pointers(float *F, uint32_t *X, void *V) {
  uint8_t Pixels[4][4];
  *(unsigned *)F = 0;      // expected-warning {{ポインターの変換}}
  *(int *)X = 0;           // expected-warning {{ポインターの変換}}
  *(unsigned *)Pixels = 0; // loose-warning {{ポインターの変換}}
  *(uint32_t *)F = 0;
  int *Heap = (int *)malloc(sizeof *Heap);
  *(float *)Heap = 0;      // expected-warning {{ポインターの変換}}
  *(char *)Heap = 0;
  *(int *)V = 0;
}

unsigned copies(const uint8_t *P, float F) {
  unsigned U;
  uint32_t X;
  memcpy(&U, P, 4);         // expected-warning {{memcpy}}
  memcpy(&U, &F, sizeof F); // expected-warning {{memcpy}}
  memcpy(&X, P, 4);
  memcpy(&U, P, sizeof U);
  return U + X;
}
