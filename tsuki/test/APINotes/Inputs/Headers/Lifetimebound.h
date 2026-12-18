int *funcToAnnotate(int *p);

struct MyClass {
    MyClass(int*);
    int *annotateThis();
    int *annotateThis2() [[tsuki::lifetimebound]];
    int *methodToAnnotate(int *p);
};
