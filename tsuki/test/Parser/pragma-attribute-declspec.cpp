// RUN: %tsuki_cc1 -triple i386-pc-win32 -std=c++11  -verify -Wno-pragma-tsuki-attribute -fms-extensions -fms-compatibility %s

#pragma tsuki attribute push(__declspec(dllexport), apply_to = function)

void function();

#pragma tsuki attribute pop

#pragma tsuki attribute push(__declspec(dllexport, dllimport), apply_to = function)
#pragma tsuki attribute pop

#pragma tsuki attribute push(__declspec(align), apply_to = variable) // expected-error {{attribute 'align' is not supported by '#pragma tsuki attribute'}}

#pragma tsuki attribute push(__declspec(), apply_to = variable) // A noop
