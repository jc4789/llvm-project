// RUN: %tsuki_cc1 -fopenmp -emit-pch -o %t.a %s
// RUN: %tsuki_cc1 -fopenmp -include-pch %t.a %s -ast-print -o - | FileCheck %s

// CHECK: #pragma tsuki loop vectorize_width(4)
// CHECK: #pragma tsuki loop interleave_count(8)
// CHECK: #pragma tsuki loop unroll_count(16){{$}}
// CHECK: #pragma tsuki loop vectorize(enable)
// CHECK: #pragma tsuki loop interleave(disable)
// CHECK: #pragma tsuki loop unroll(disable)
// CHECK: #pragma tsuki loop distribute(enable)
// CHECK: #pragma tsuki loop vectorize(disable)
// CHECK: #pragma tsuki loop interleave(enable)
// CHECK: #pragma tsuki loop unroll(full)
// CHECK: #pragma tsuki loop distribute(disable)
// FIXME: "#pragma unroll (enable)" is invalid and is not the input source.
// CHECK: #pragma unroll (enable){{$}}
// CHECK: #pragma unroll (32){{$}}
// CHECK: #pragma nounroll{{$}}
// CHECK: #pragma tsuki loop vectorize_width(V)
// CHECK: #pragma tsuki loop interleave_count(I)
// CHECK: #pragma omp loop bind(thread)
// CHECK: #pragma omp loop bind(parallel)
// CHECK: #pragma omp loop bind(teams)

#ifndef HEADER
#define HEADER

class pragma_test {
public:
  inline void run1(int *List, int Length) {
    int i = 0;
#pragma tsuki loop vectorize_width(4)
#pragma tsuki loop interleave_count(8)
#pragma tsuki loop unroll_count(16)
    while (i < Length) {
      List[i] = i;
      i++;
    }
  }

  inline void run2(int *List, int Length) {
    int i = 0;
#pragma tsuki loop vectorize(enable)
#pragma tsuki loop interleave(disable)
#pragma tsuki loop unroll(disable)
#pragma tsuki loop distribute(enable)
    while (i - 1 < Length) {
      List[i] = i;
      i++;
    }
  }

  inline void run3(int *List, int Length) {
    int i = 0;
#pragma tsuki loop vectorize(disable)
#pragma tsuki loop interleave(enable)
#pragma tsuki loop unroll(full)
#pragma tsuki loop distribute(disable)
    while (i - 3 < Length) {
      List[i] = i;
      i++;
    }
  }

  inline void run4(int *List, int Length) {
    int i = 0;
#pragma unroll
    while (i - 3 < Length) {
      List[i] = i;
      i++;
    }
  }

  inline void run5(int *List, int Length) {
    int i = 0;
#pragma unroll 32
    while (i - 3 < Length) {
      List[i] = i;
      i++;
    }
  }

  inline void run6(int *List, int Length) {
    int i = 0;
#pragma nounroll
    while (i - 3 < Length) {
      List[i] = i;
      i++;
    }
  }

  template <int V, int I>
  inline void run7(int *List, int Length) {
#pragma tsuki loop vectorize_width(V)
#pragma tsuki loop interleave_count(I)
    for (int i = 0; i < Length; i++) {
      List[i] = i;
    }
  }

  inline void run8(int *List, int Length) {
    int i = 0;
#pragma omp loop bind(thread)
    for (int i = 0; i < Length; i++) {
      List[i] = i;
    }
  }

  inline void run9(int *List, int Length) {
    int i = 0;
#pragma omp loop bind(parallel)
    for (int i = 0; i < Length; i++) {
      List[i] = i;
    }
  }

  inline void run10(int *List, int Length) {
    int i = 0;
    int j = 0;
    #pragma omp teams
    for (int i = 0; i < Length; i++) {
      #pragma omp loop bind(teams)
      for (int j = 0; j < Length; j++) {
        List[i] = i+j;
      }
    }
  }

};
#else
void test() {
  int List[100];

  pragma_test pt;

  pt.run1(List, 100);
  pt.run2(List, 100);
  pt.run3(List, 100);
  pt.run4(List, 100);
  pt.run5(List, 100);
  pt.run6(List, 100);
  pt.run7<2, 4>(List, 100);
  pt.run8(List, 100);
  pt.run9(List, 100);
  pt.run10(List, 100);
}

#endif
