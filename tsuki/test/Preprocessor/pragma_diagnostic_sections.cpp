// RUN: %tsuki_cc1 -fsyntax-only -Wall -Wunused-macros -Wunused-parameter -Wno-uninitialized -verify %s

struct S {
    void m1() { int b; while (b==b); } // expected-warning {{always evaluates to true}}

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wtautological-compare"
    void m2() { int b; while (b==b); }
#pragma tsuki diagnostic pop

    void m3() { int b; while (b==b); } // expected-warning {{always evaluates to true}}
};

//------------------------------------------------------------------------------

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wtautological-compare"
template <typename T>
struct TS {
    void m() { T b; while (b==b); }
};
#pragma tsuki diagnostic pop

void f() {
    TS<int> ts;
    ts.m();
}

//------------------------------------------------------------------------------

#define UNUSED_MACRO1 // expected-warning {{macro is not used}}

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wunused-macros"
#define UNUSED_MACRO2
#pragma tsuki diagnostic pop

//------------------------------------------------------------------------------

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wreturn-type"
int g() { }
#pragma tsuki diagnostic pop

//------------------------------------------------------------------------------

void ww(
#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wunused-parameter"
        int x,
#pragma tsuki diagnostic pop
        int y) // expected-warning {{unused}}
{
}

//------------------------------------------------------------------------------

struct S2 {
    int x, y;
    S2() : 
#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wreorder"
    y(),
    x()
#pragma tsuki diagnostic pop
    {}
};

//------------------------------------------------------------------------------

#define MYMACRO \
    _Pragma("tsuki diagnostic push") \
    _Pragma("tsuki diagnostic ignored \"-Wunknown-pragmas\"") \
    _Pragma("tsuki diagnostic pop")
MYMACRO
#undef MYMACRO

//------------------------------------------------------------------------------
