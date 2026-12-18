// RUN: %tsuki_cc1 -fsyntax-only -verify -pedantic %s

#pragma tsuki diagnostic pop // expected-warning{{pragma diagnostic pop could not pop, no matching push}}

#pragma tsuki diagnostic puhs // expected-warning {{pragma diagnostic expected 'error', 'warning', 'ignored', 'fatal', 'push', or 'pop'}}

int a = 'df'; // expected-warning{{multi-character character constant}}

#pragma tsuki diagnostic push
#pragma tsuki diagnostic ignored "-Wmultichar"

int b = 'df'; // no warning.
#pragma tsuki diagnostic pop

int c = 'df';  // expected-warning{{multi-character character constant}}

#pragma tsuki diagnostic pop // expected-warning{{pragma diagnostic pop could not pop, no matching push}}

// Test -Weverything

void ppo0(void){} // first verify that we do not give anything on this
#pragma tsuki diagnostic push // now push

#pragma tsuki diagnostic warning "-Weverything" 
void ppr1(void){} // expected-warning {{no previous prototype for function 'ppr1'}}
// expected-note@-1{{declare 'static' if the function is not intended to be used outside of this translation unit}}

#pragma tsuki diagnostic push // push again
#pragma tsuki diagnostic ignored "-Weverything"  // Set to ignore in this level.
void pps2(void){}
#pragma tsuki diagnostic warning "-Weverything"  // Set to warning in this level.
void ppt2(void){} // expected-warning {{no previous prototype for function 'ppt2'}}
// expected-note@-1{{declare 'static' if the function is not intended to be used outside of this translation unit}}
#pragma tsuki diagnostic error "-Weverything"  // Set to error in this level.
void ppt3(void){} // expected-error {{no previous prototype for function 'ppt3'}}
// expected-note@-1{{declare 'static' if the function is not intended to be used outside of this translation unit}}
#pragma tsuki diagnostic pop // pop should go back to warning level

void pps1(void){} // expected-warning {{no previous prototype for function 'pps1'}}
// expected-note@-1{{declare 'static' if the function is not intended to be used outside of this translation unit}}


#pragma tsuki diagnostic pop // Another pop should disble it again
void ppu(void){}

