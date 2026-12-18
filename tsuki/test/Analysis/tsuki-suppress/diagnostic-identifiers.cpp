// RUN: %tsuki_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s

void tsuki_analyzer_warnIfReached();

// Tests for [[tsuki::suppress]] with diagnostic identifier arguments.

// ============================================================================
// Group A: Bare [[tsuki::suppress]] vs. with identifier
// ============================================================================

void bare_suppress() {
  [[tsuki::suppress]] {
    tsuki_analyzer_warnIfReached(); // no-warning: bare suppress works
  }
}

void suppress_with_identifier() {
  // FIXME: This should suppress debug.ExprInspection warnings, but currently
  // any identifier makes the suppression a no-op.
  [[tsuki::suppress("debug.ExprInspection")]] {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

void suppress_with_wrong_identifier() {
  // Even with the wrong checker name, the current behavior is the same:
  // any identifier makes the suppression a no-op.
  [[tsuki::suppress("alpha.SomeOtherChecker")]] {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group B: Identifier on declarations
// ============================================================================

[[tsuki::suppress]] void decl_bare_suppress() {
  tsuki_analyzer_warnIfReached(); // no-warning
}

// FIXME: Should suppress, but currently identifiers disable suppression.
[[tsuki::suppress("debug.ExprInspection")]] void decl_with_identifier() {
  tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
}

// ============================================================================
// Group C: Identifier on class
// ============================================================================

struct [[tsuki::suppress]] C_BareSuppressedClass {
  void method() {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
};

// FIXME: Should suppress, but identifiers disable suppression.
struct [[tsuki::suppress("core")]] C_IdentifierSuppressedClass {
  void method() {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
};

// ============================================================================
// Group D: Multiple identifiers
// ============================================================================

void multiple_identifiers() {
  // FIXME: Multiple identifiers — currently treated as a no-op.
  [[tsuki::suppress("core.NullDereference", "core.DivideZero")]] {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group E: Empty string identifier
// ============================================================================

void empty_string_identifier() {
  // An empty string is still a non-empty identifier list.
  [[tsuki::suppress("")]] {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group F: Mixed — bare suppress and identifier suppress in same function
// ============================================================================

void mixed_suppressions() {
  [[tsuki::suppress]] {
    tsuki_analyzer_warnIfReached(); // no-warning: bare suppress works
  }

  // FIXME: Should suppress too, but identifiers disable it.
  [[tsuki::suppress("debug.ExprInspection")]] {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
}

// ============================================================================
// Group G: Identifier on namespace
// ============================================================================

namespace [[tsuki::suppress]] G_BareNS {
  void func() {
    tsuki_analyzer_warnIfReached(); // no-warning
  }
} // namespace G_BareNS

// FIXME: Should suppress, but identifiers disable it.
namespace [[tsuki::suppress("core")]] G_IdentifierNS {
  void func() {
    tsuki_analyzer_warnIfReached(); // expected-warning{{REACHABLE}}
  }
} // namespace G_IdentifierNS
