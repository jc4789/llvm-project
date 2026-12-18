// RUN: %tsuki_cc1 -fmodules -fmodules-local-submodule-visibility %s -verify -Werror=undefined-inline

#pragma tsuki module build A1
module A1 { export * }
#pragma tsuki module contents
#pragma tsuki module begin A1
template<typename T> class A {};
template<typename T> inline bool f(const A<T>&) { return T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build A2
module A2 { export * }
#pragma tsuki module contents
#pragma tsuki module begin A2
#pragma tsuki module load A1
template<typename T> class A {};
template<typename T> inline bool f(const A<T>&) { return T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module build A3
module A3 { export * }
#pragma tsuki module contents
#pragma tsuki module begin A3
template<typename T> class A {};
template<typename T> inline bool f(const A<T>&) { return T::error; }
#pragma tsuki module end
#pragma tsuki module endbuild

#pragma tsuki module load A3
#pragma tsuki module import A2
// expected-error@* {{cannot be used prior to}}
bool y(A<int> o) { return f(o); } // expected-note {{instantiation of}}
