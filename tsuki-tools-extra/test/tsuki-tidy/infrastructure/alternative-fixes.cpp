// RUN: %check_tsuki_tidy %s "llvm-namespace-comment,tsuki-diagnostic-*" %t -- --fix-notes
void foo(int a) {
  if (a = 1) {
    // CHECK-NOTES: [[@LINE-1]]:9: warning: using the result of an assignment as a condition without parentheses [tsuki-diagnostic-parentheses]
    // CHECK-NOTES: [[@LINE-2]]:9: note: place parentheses around the assignment to silence this warning
    // CHECK-NOTES: [[@LINE-3]]:9: note: use '==' to turn this assignment into an equality comparison
    // As we have 2 conflicting fixes in notes, don't apply any fix.
    // CHECK-FIXES: if (a = 1) {
  }
}
