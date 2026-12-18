// RUN: %tsuki_cc1 -fmodules -x c++-module-map %s -fmodule-name=__usr_include -verify
// RUN: %tsuki_cc1 -fmodules -x c++-module-map %s -fmodule-name=__usr_include -verify -DIMPORT

module __usr_include {
  module stddef {}
  module stdlib {}
}

#pragma tsuki module contents

// expected-no-diagnostics

#pragma tsuki module begin __usr_include.stddef
  #define NULL 0
#pragma tsuki module end

#pragma tsuki module begin __usr_include.stdlib
  #ifdef IMPORT
    #pragma tsuki module import __usr_include.stddef
  #else
    #pragma tsuki module begin __usr_include.stddef
      #define NULL 0
    #pragma tsuki module end
  #endif

  void *f() { return NULL; } // ok, NULL is visible here
#pragma tsuki module end
