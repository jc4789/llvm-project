// RUN: tsuki-format -style=LLVM -i --dry-run %s 2> %t.stderr
// RUN: grep -E "(.*)code should be tsuki-formatted(.*)" %t.stderr

int a ;
