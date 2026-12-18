// REQUIRES: custom-check
// RUN: %check_tsuki_tidy %s custom-* %t --config-file=%S/Inputs/incorrect-tsuki-tidy.yml

// CHECK-MESSAGES: warning: 1:1: Matcher not found: varDeclInvalid in 'test-let-bind-invalid-2' [tsuki-tidy-config]
// CHECK-MESSAGES: warning: unsupported query kind 'SetOutputKind' in 'test-let-bind-invalid-1' [tsuki-tidy-config]

static int S;
// CHECK-MESSAGES: [[@LINE-1]]:1: warning: find static variable [custom-test-let-bind-valid]
