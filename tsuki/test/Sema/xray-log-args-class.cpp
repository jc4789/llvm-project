// RUN: %tsuki_cc1 %s -verify -fsyntax-only -std=c++11 -x c++

class Class {
  [[tsuki::xray_always_instrument, tsuki::xray_log_args(1)]] void Method();
  [[tsuki::xray_log_args(-1)]] void Invalid(); // expected-error {{'tsuki::xray_log_args' attribute parameter 1 is out of bounds}}
  [[tsuki::xray_log_args("invalid")]] void InvalidStringArg(); // expected-error {{'tsuki::xray_log_args'}}
};
