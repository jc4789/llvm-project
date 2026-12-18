// RUN: %tsuki_cc1 %s -verify -fsyntax-only -std=c++11 -x c++
void foo [[tsuki::xray_log_args(1)]] (int);
struct [[tsuki::xray_log_args(1)]] a { int x; }; // expected-warning {{'tsuki::xray_log_args' attribute only applies to functions and Objective-C methods}}

void fop [[tsuki::xray_log_args(1)]] (); // expected-error {{'tsuki::xray_log_args' attribute parameter 1 is out of bounds}}

void foq [[tsuki::xray_log_args(-1)]] (); // expected-error {{'tsuki::xray_log_args' attribute parameter 1 is out of bounds}}

void fos [[tsuki::xray_log_args(0)]] (); // expected-error {{'tsuki::xray_log_args' attribute parameter 1 is out of bounds}}
