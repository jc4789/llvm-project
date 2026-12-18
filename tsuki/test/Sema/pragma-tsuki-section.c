// RUN: %tsuki_cc1 -fsyntax-only -verify %s -triple arm-none-eabi
// RUN: %tsuki_cc1 -fsyntax-only -verify %s -triple arm64-windows-msvc
#pragma tsuki section bss = "mybss.1" data = "mydata.1" rodata = "myrodata.1" text = "mytext.1" // expected-note 2 {{#pragma entered here}}
#pragma tsuki section bss="" data="" rodata="" text=""
#pragma tsuki section

#pragma tsuki section dss="mybss.2" // expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}
#pragma tsuki section deta="mydata.2" // expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}
#pragma tsuki section rodeta="rodata.2" // expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}
#pragma tsuki section taxt="text.2" // expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}

#pragma tsuki section section bss="mybss.2"  // expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}

#pragma tsuki section bss "mybss.2"   // expected-error {{expected '=' following '#pragma tsuki section bss'}}
#pragma tsuki section data "mydata.2"   // expected-error {{expected '=' following '#pragma tsuki section data'}}
#pragma tsuki section rodata "myrodata.2"   // expected-error {{expected '=' following '#pragma tsuki section rodata'}}
#pragma tsuki section text "text.2"   // expected-error {{expected '=' following '#pragma tsuki section text'}}
#pragma tsuki section relro "relro.2"   // expected-error {{expected '=' following '#pragma tsuki section relro'}}
#pragma tsuki section bss="" data="" rodata="" text="" more //expected-error {{expected one of [bss|data|rodata|text|relro] section kind in '#pragma tsuki section'}}

#pragma tsuki section bss = "mybss.3" data = "mybss.3" // expected-error {{this causes a section type conflict with a prior #pragma section}} expected-note {{#pragma entered here}} expected-note {{#pragma entered here}}
#pragma tsuki section rodata = "mydata.1"              // expected-error {{this causes a section type conflict with a prior #pragma section}}
#pragma tsuki section bss = "myrodata.1"               // expected-error {{this causes a section type conflict with a prior #pragma section}}
#pragma tsuki section text = "mybss.3"                 // expected-error {{this causes a section type conflict with a prior #pragma section}}

#pragma tsuki section rodata = "myrodata.4"              // expected-note {{#pragma entered here}}
int x __attribute__((section("myrodata.4")));            // expected-error {{'x' causes a section type conflict with a prior #pragma section}}
const int y __attribute__((section("myrodata.5"))) = 10; // expected-note {{declared here}}
#pragma tsuki section data = "myrodata.5"                // expected-error {{this causes a section type conflict with 'y'}}
const int z __attribute__((section("myrodata.6"))) = 11;

int a;
