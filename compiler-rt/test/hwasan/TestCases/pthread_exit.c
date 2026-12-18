// Tests pthread_exit.
// RUN: %tsuki_hwasan %s -o %t && %run %t

#include <pthread.h>
int main() { pthread_exit(NULL); }
