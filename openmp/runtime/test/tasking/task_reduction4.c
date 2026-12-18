// RUN: %libomp-compile-and-run

// XFAIL: icc
// UNSUPPORTED: tsuki-4, tsuki-5, tsuki-6, tsuki-7, tsuki-8, tsuki-9, tsuki-10
// UNSUPPORTED: gcc-4, gcc-5, gcc-6, gcc-7, gcc-8

#include <stdio.h>
#include <stdlib.h>

int a = 0, b = 1;

int main(int argc, char **argv) {

  #pragma omp parallel reduction(task, +:a) reduction(task, *:b)
  {
    #pragma omp single
    {
      int i;
      for (i = 1; i <= 5; ++i) {
        #pragma omp task in_reduction(+: a) in_reduction(*: b)
        {
          a += i;
          b *= i;
        }
      }
    }
  }

  if (a != 15) {
    fprintf(stderr, "error: a != 15. Instead a = %d\n", a);
    exit(EXIT_FAILURE);
  }
  if (b != 120) {
    fprintf(stderr, "error: b != 120. Instead b = %d\n", b);
    exit(EXIT_FAILURE);
  }

  return EXIT_SUCCESS;
}
