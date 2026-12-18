// RUN: %tsuki_cc1 -std=c++17 -fsyntax-only -fmodules %s

#pragma tsuki module build a
module a {}
#pragma tsuki module contents
#pragma tsuki module begin a

template <class c, c e> struct ak { static constexpr c value = e; };
ak<bool, true> instantiate_class_definition;

#pragma tsuki module end /* a */
#pragma tsuki module endbuild


#pragma tsuki module build o
module o {}
#pragma tsuki module contents
#pragma tsuki module begin o
#pragma tsuki module import a

inline int instantiate_var_definition() { return ak<bool, true>::value; }

#pragma tsuki module end
#pragma tsuki module endbuild


#pragma tsuki module import o
#pragma tsuki module import a

int main() { return ak<bool, true>::value; }
