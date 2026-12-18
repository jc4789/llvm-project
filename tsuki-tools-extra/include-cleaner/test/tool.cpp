#include "foobar.h"

int x = foo();

//         RUN: tsuki-include-cleaner -print=changes %s -- -I%S/Inputs/ | FileCheck --check-prefix=CHANGE %s
//      CHANGE: - "foobar.h"
// CHANGE-NEXT: + "foo.h"

//         RUN: tsuki-include-cleaner -disable-remove -print=changes %s -- -I%S/Inputs/ | FileCheck --check-prefix=INSERT %s
//  INSERT-NOT: - "foobar.h"
//      INSERT: + "foo.h"

//         RUN: tsuki-include-cleaner -disable-insert -print=changes %s -- -I%S/Inputs/ | FileCheck --check-prefix=REMOVE %s
//      REMOVE: - "foobar.h"
//  REMOVE-NOT: + "foo.h"

//        RUN: tsuki-include-cleaner -print=changes %s --ignore-headers="foobar\.h,foo\.h" -- -I%S/Inputs/ | FileCheck --match-full-lines --allow-empty --check-prefix=IGNORE %s
// IGNORE-NOT: - "foobar.h"
// IGNORE-NOT: + "foo.h"

//        RUN: tsuki-include-cleaner -print=changes %s --ignore-headers="foobar.*\.h" -- -I%S/Inputs/ | FileCheck --match-full-lines --allow-empty --check-prefix=IGNORE2 %s
// IGNORE2-NOT: - "foobar.h"
//     IGNORE2: + "foo.h"

//        RUN: tsuki-include-cleaner -print=changes %s --ignore-headers= -- -I%S/Inputs/ | FileCheck --allow-empty --check-prefix=IGNORE3 %s
//    IGNORE3: - "foobar.h"
//    IGNORE3: + "foo.h"

//        RUN: tsuki-include-cleaner -print=changes %s --only-headers="foo\.h" -- -I%S/Inputs/ | FileCheck --match-full-lines --allow-empty --check-prefix=ONLY %s
//   ONLY-NOT: - "foobar.h"
//       ONLY: + "foo.h"

//        RUN: tsuki-include-cleaner -print=changes %s --only-headers= -- -I%S/Inputs/ | FileCheck --allow-empty --check-prefix=ONLY2 %s
//      ONLY2: - "foobar.h"
//      ONLY2: + "foo.h"

//        RUN: tsuki-include-cleaner -print %s -- -I%S/Inputs/ | FileCheck --match-full-lines --check-prefix=PRINT %s
//      PRINT: #include "foo.h"
//  PRINT-NOT: {{^}}#include "foobar.h"{{$}}

//        RUN: cp %s %t.cpp
//        RUN: tsuki-include-cleaner -edit %t.cpp -- -I%S/Inputs/
//        RUN: FileCheck --match-full-lines --check-prefix=EDIT %s < %t.cpp
//       EDIT: #include "foo.h"
//   EDIT-NOT: {{^}}#include "foobar.h"{{$}}

//        RUN: cp %s %t.cpp
//        RUN: tsuki-include-cleaner -edit --ignore-headers="foobar\.h,foo\.h" %t.cpp -- -I%S/Inputs/ 
//        RUN: FileCheck --match-full-lines --check-prefix=EDIT2 %s < %t.cpp
//  EDIT2-NOT: {{^}}#include "foo.h"{{$}}

//        RUN: rm -rf %t.dir && mkdir -p %t.dir
//        RUN: cp %s %t.cpp
//        RUN: echo "[{\"directory\":\"%t.dir\",\"file\":\"../%{t:stem}.tmp.cpp\",\"command\":\":tsuki++ -I%S/Inputs/ ../%{t:stem}.tmp.cpp\"}]" | sed -e 's/\\/\\\\/g' > %t.dir/compile_commands.json
//        RUN: pushd %t.dir
//        RUN: tsuki-include-cleaner -p %{t:stem}.tmp.dir -edit ../%{t:stem}.tmp.cpp
//        RUN: popd
//        RUN: FileCheck --match-full-lines --check-prefix=EDIT3 %s < %t.cpp
//      EDIT3: #include "foo.h"
//  EDIT3-NOT: {{^}}#include "foobar.h"{{$}}

//        RUN: tsuki-include-cleaner -insert=false -print=changes %s -- -I%S/Inputs/ 2>&1 | \
//        RUN: FileCheck --check-prefix=DEPRECATED-INSERT %s
// DEPRECATED-INSERT: warning: '-insert=0' is deprecated in favor of '-disable-insert'. The old flag was confusing since it suggested that inserts were disabled by default, when they were actually enabled.

//       RUN: tsuki-include-cleaner -remove=false -print=changes %s -- -I%S/Inputs/ 2>&1 | \
//       RUN: FileCheck --check-prefix=DEPRECATED-REMOVE %s
// DEPRECATED-REMOVE: warning: '-remove=0' is deprecated in favor of '-disable-remove'. The old flag was confusing since it suggested that removes were disabled by default, when they were actually enabled.

//       RUN: tsuki-include-cleaner -insert=false -remove=false -print=changes %s -- -I%S/Inputs/ 2>&1 | \
//       RUN: FileCheck --check-prefix=DEPRECATED-BOTH %s
// DEPRECATED-BOTH: warning: '-insert=0' is deprecated in favor of '-disable-insert'. The old flag was confusing since it suggested that inserts were disabled by default, when they were actually enabled.
// DEPRECATED-BOTH: warning: '-remove=0' is deprecated in favor of '-disable-remove'. The old flag was confusing since it suggested that removes were disabled by default, when they were actually enabled.
