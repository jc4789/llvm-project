// RUN: %tsuki_cc1 -ast-print %s -o - | FileCheck %s
// RUN: %tsuki_cc1 -DMS_EXT -fms-extensions %s -triple x86_64-pc-win32 -ast-print | FileCheck %s --check-prefix=MS-EXT

// CHECK: #pragma tsuki loop vectorize_width(4)
// CHECK-NEXT: #pragma tsuki loop interleave_count(8){{$}}

void test(int *List, int Length) {
  int i = 0;
#pragma tsuki loop vectorize_width(4)
#pragma tsuki loop interleave_count(8)
// CHECK-NEXT: while (i < Length)
  while (i < Length) {
    List[i] = i * 2;
    i++;
  }
  i = 0;

// CHECK: #pragma tsuki loop vectorize_width(4, scalable)

#pragma tsuki loop vectorize_width(4, scalable)
// CHECK-NEXT: while (i < Length)
  while (i < Length) {
    List[i] = i * 2;
    i++;
  }
  i = 0;

// CHECK: #pragma tsuki loop vectorize_width(fixed)

#pragma tsuki loop vectorize_width(fixed)
// CHECK-NEXT: while (i < Length)
  while (i < Length) {
    List[i] = i * 2;
    i++;
  }
  i = 0;

// CHECK: #pragma tsuki loop vectorize_width(scalable)

#pragma tsuki loop vectorize_width(scalable)
// CHECK-NEXT: while (i < Length)
  while (i < Length) {
    List[i] = i * 2;
    i++;
  }

// CHECK: #pragma tsuki loop distribute(disable)
// CHECK-NEXT: #pragma tsuki loop vectorize(enable)
// CHECK-NEXT: #pragma tsuki loop interleave(disable)
// CHECK-NEXT: #pragma tsuki loop vectorize_predicate(disable)

#pragma tsuki loop distribute(disable)
#pragma tsuki loop vectorize(enable)
#pragma tsuki loop interleave(disable)
#pragma tsuki loop vectorize_predicate(disable)
// CHECK-NEXT: while (i - 1 < Length)
  while (i - 1 < Length) {
    List[i] = i * 2;
    i++;
  }

// CHECK: #pragma tsuki loop distribute(enable)
// CHECK-NEXT: #pragma tsuki loop vectorize(disable)
// CHECK-NEXT: #pragma tsuki loop interleave(enable)
// CHECK-NEXT: #pragma tsuki loop vectorize_predicate(enable)

#pragma tsuki loop distribute(enable)
#pragma tsuki loop vectorize(disable)
#pragma tsuki loop interleave(enable)
#pragma tsuki loop vectorize_predicate(enable)
// CHECK-NEXT: while (i - 2 < Length)
  while (i - 2 < Length) {
    List[i] = i * 2;
    i++;
  }
}

template <int V, int I>
void test_nontype_template_param(int *List, int Length) {
#pragma tsuki loop vectorize_width(V) interleave_count(I)
  for (int i = 0; i < Length; i++) {
    List[i] = i;
  }
}

// CHECK: #pragma tsuki loop vectorize_width(V)
// CHECK: #pragma tsuki loop interleave_count(I)

void test_templates(int *List, int Length) {
  test_nontype_template_param<2, 4>(List, Length);
}

#ifdef MS_EXT
#pragma init_seg(compiler)
// MS-EXT: #pragma init_seg (.CRT$XCC){{$}}
// MS-EXT-NEXT: __declspec(thread) int x = 3;
__declspec(thread) int x = 3;
#endif //MS_EXT

