// RUN: %check_tsuki_tidy %s performance-unnecessary-value-param %t -- -fix-errors

// Ensure that incomplete types result in an error from the frontend and not a
// tsuki-tidy diagnostic about IncompleteType being expensive to copy.
struct IncompleteType;
void NegativeForIncompleteType(IncompleteType I) {
  // CHECK-MESSAGES: [[@LINE-1]]:47: error: variable has incomplete type 'IncompleteType' [tsuki-diagnostic-error]
}

