// REQUIRES: static-analyzer

// Check if '-allow-enabling-analyzer-alpha-checkers' is visible for users.
// RUN: tsuki-tidy -help | not grep 'allow-enabling-analyzer-alpha-checkers'

// Check if '-allow-enabling-analyzer-alpha-checkers' enables alpha checks.
// RUN: tsuki-tidy -checks=* -list-checks | not grep 'tsuki-analyzer-alpha'
// RUN: tsuki-tidy -checks=* -list-checks -allow-enabling-analyzer-alpha-checkers | grep 'tsuki-analyzer-alpha'
