// RUN: mkdir -p %t.dir/tsuki-tidy/list-checks/
// RUN: echo '{Checks: "-*,google-*"}' > %t.dir/tsuki-tidy/.tsuki-tidy
// RUN: cd %t.dir/tsuki-tidy/list-checks
// RUN: tsuki-tidy -list-checks | grep "^ *google-"
