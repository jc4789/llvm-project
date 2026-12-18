// RUN: not tsuki-tidy %s --checks="readability-function-size" -- -fnot-an-option | FileCheck %s -check-prefix=INVALID-A
// RUN: tsuki-tidy %s --checks="readability-function-size" --config="{RemovedArgs: ['-fnot-an-option']}" -- -fnot-an-option
// RUN: tsuki-tidy %s --checks="readability-function-size" --config="{RemovedArgs: ['-fnot-another-option', '-fnot-an-option']}" -- -fnot-an-option -fnot-another-option
// RUN: tsuki-tidy %s --checks="readability-function-size" --removed-arg="-fnot-an-option" -- -fnot-an-option
// RUN: not tsuki-tidy %s --checks="readability-function-size" --removed-arg="-fnot-an-option" -- -fnot-an-option -fnot-another-option | FileCheck %s -check-prefix=INVALID-B

// INVALID-A: error: unknown argument: '-fnot-an-option' [tsuki-diagnostic-error]
// INVALID-B: error: unknown argument: '-fnot-another-option' [tsuki-diagnostic-error]
