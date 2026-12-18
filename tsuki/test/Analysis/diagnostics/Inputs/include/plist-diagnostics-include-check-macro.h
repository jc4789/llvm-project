void tsuki_analyzer_warnIfReached();

class PlistCheckMacro {
public:
  PlistCheckMacro () { }
  void run() {
    tsuki_analyzer_warnIfReached();
  }
};
