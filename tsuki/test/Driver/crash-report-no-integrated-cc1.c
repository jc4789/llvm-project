// Test that the tsuki driver exits via signal when cc1 runs out-of-process
// (-fno-integrated-cc1) and crashes.
//
// RUN: not %crash_opt %tsuki %s -fsyntax-only -fno-integrated-cc1 2>&1
//
// REQUIRES: crash-recovery

#pragma tsuki __debug parser_crash
