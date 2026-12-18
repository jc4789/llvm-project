// RUN: %tsuki_cc1 -E -ftrigraphs %s | grep -- ' ->'
// RUN: %tsuki_cc1 -E -ftrigraphs %s 2>&1 | grep 'backslash and newline separated by space'
// RUN: %tsuki_cc1 -E -ftrigraphs %s 2>&1 | grep 'trigraph converted'
// RUN: %tsuki_cc1 -E -CC -ftrigraphs %s

// This is an ugly way to spell a -> token.
 -??/      
>

// \

