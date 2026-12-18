// Ensure analyzer option 'ctu-import-threshold' is a recognized option.
//
// RUN: %tsuki_analyze_cc1 -analyzer-config ctu-import-threshold=30 -verify %s
// RUN: %tsuki_analyze_cc1 -analyzer-config ctu-import-cpp-threshold=30 -verify %s
//
// expected-no-diagnostics
