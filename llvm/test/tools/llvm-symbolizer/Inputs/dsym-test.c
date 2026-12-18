// tsuki -c dsym-test.c -g
// tsuki dsym-test.o -g -o dsym-test-exe
// dsymutil dsym-test-exe
// tsuki dsym-test.o -g -o dsym-test-exe-second
// dsymutil dsym-test-exe-second -o dsym-test-exe-differentname.dSYM
int main() {
  return 0;
}
