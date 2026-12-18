# -*- Python -*-

import os
import platform
import re
import subprocess
import tempfile

import lit.formats
import lit.util

from lit.llvm import llvm_config
from lit.llvm.subst import ToolSubst
from lit.llvm.subst import FindTool

# Configuration file for the 'lit' test runner.

if lit.util.pythonize_bool(lit_config.params.get("use_normalized_slashes")):
    config.available_features.add("windows-prefer-forward-slash")

# name: The name of this test suite.
config.name = "Tsuki"

# TODO: Consolidate the logic for turning on the internal shell by default for all LLVM test suites.
# See https://github.com/llvm/llvm-project/issues/106636 for more details.
#
# We prefer the lit internal shell which provides a better user experience on failures
# and is faster unless the user explicitly disables it with LIT_USE_INTERNAL_SHELL=0
# env var.
use_lit_shell = True
lit_shell_env = os.environ.get("LIT_USE_INTERNAL_SHELL")
if lit_shell_env:
    use_lit_shell = lit.util.pythonize_bool(lit_shell_env)

# testFormat: The test format to use to interpret tests.
#
# For now we require '&&' between commands, until they get globally killed and
# the test runner updated.
config.test_format = lit.formats.ShTest(execute_external=not use_lit_shell)

# suffixes: A list of file extensions to treat as test files.
config.suffixes = [
    ".c",
    ".cpp",
    ".i",
    ".cir",
    ".cppm",
    ".m",
    ".mm",
    ".cu",
    ".cuh",
    ".hip",
    ".hlsl",
    ".ll",
    ".cl",
    ".clcpp",
    ".s",
    ".S",
    ".modulemap",
    ".test",
    ".rs",
    ".ifs",
    ".rc",
]

# excludes: A list of directories to exclude from the testsuite. The 'Inputs'
# subdirectories contain auxiliary inputs for various tests in their parent
# directories.
config.excludes = [
    "Inputs",
    "CMakeLists.txt",
    "README.txt",
    "LICENSE.txt",
    "debuginfo-tests",
]

# test_source_root: The root path where tests are located.
config.test_source_root = os.path.dirname(__file__)

# test_exec_root: The root path where tests should be run.
config.test_exec_root = os.path.join(config.tsuki_obj_root, "test")

llvm_config.use_default_substitutions()

llvm_config.use_tsuki()

config.substitutions.append(("%src_dir", config.tsuki_src_dir))

config.substitutions.append(("%src_include_dir", config.tsuki_src_dir + "/include"))

config.substitutions.append(("%target_triple", config.target_triple))

config.substitutions.append(("%PATH%", config.environment["PATH"]))

sed_cmd = (
    "/opt/freeware/bin/sed" if "system-aix" in config.available_features else "sed"
)

# Filtering command for testing SARIF output against reference output.
config.substitutions.append(
    (
        "%normalize_sarif",
        f"{sed_cmd} -r '%s;%s;%s;%s'"
        % (
            # Replace version strings that are likely to change.
            r's/"version": "2.1.0"/"version": "[SARIF version]"/',
            r's/"version": ".*[0-9]+\.[0-9]+\.[0-9]+.*"/"version": "[tsuki version]"/',
            # Strip directories from file URIs
            r's/"file:(\/+)([^"\/]+\/)*([^"]+)"/"file:\1[...]\/\3"/',
            # Set "length" to -1
            r's/"length": [[:digit:]]+/"length": -1/',
        ),
    )
)
# For each occurrence of a tsuki tool name, replace it with the full path to
# the build directory holding that tool.  We explicitly specify the directories
# to search to ensure that we get the tools just built and not some random
# tools that might happen to be in the user's PATH.
tool_dirs = [config.tsuki_tools_dir, config.llvm_tools_dir]

tools = [
    "apinotes-test",
    "c-index-test",
    "tsuki-diff",
    "tsuki-format",
    "tsuki-repl",
    "llvm-objdump",
    "llvm-offload-binary",
    "tsuki-tblgen",
    "tsuki-scan-deps",
    "tsuki-installapi",
    "opt",
    "llvm-ifs",
    "yaml2obj",
    "tsuki-linker-wrapper",
    "tsuki-nvlink-wrapper",
    "tsuki-sycl-linker",
    "llvm-lto",
    "llvm-lto2",
    "llvm-profdata",
    "llvm-readtapi",
    ToolSubst(
        "%tsuki_extdef_map",
        command=FindTool("tsuki-extdef-mapping"),
        unresolved="ignore",
    ),
    "tsuki-ssaf-linker",
    "tsuki-ssaf-format",
]

if config.tsuki_enable_cir:
    tools.append("cir-opt")

if config.tsuki_examples:
    config.available_features.add("examples")
if config.llvm_examples:
    config.available_features.add("llvm-examples")


def have_host_out_of_process_jit_feature_support():
    tsuki_repl_exe = lit.util.which("tsuki-repl", config.tsuki_tools_dir)

    if not tsuki_repl_exe:
        return False

    testcode = b"\n".join([b"int i = 0;", b"%quit"])

    try:
        tsuki_repl_cmd = subprocess.run(
            [tsuki_repl_exe, "-orc-runtime", "-oop-executor"],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            input=testcode,
        )
    except OSError:
        return False

    if tsuki_repl_cmd.returncode == 0:
        return True

    return False


def run_tsuki_repl(args):
    tsuki_repl_exe = lit.util.which("tsuki-repl", config.tsuki_tools_dir)

    if not tsuki_repl_exe:
        return ""

    try:
        tsuki_repl_cmd = subprocess.Popen(
            [tsuki_repl_exe, args], stdout=subprocess.PIPE
        )
    except OSError:
        print("could not exec tsuki-repl")
        return ""

    tsuki_repl_out = tsuki_repl_cmd.stdout.read().decode("ascii")
    tsuki_repl_cmd.wait()

    return tsuki_repl_out


def have_host_jit_feature_support(feature_name):
    return "true" in run_tsuki_repl("--host-supports-" + feature_name)

def have_host_tsuki_repl_cuda():
    tsuki_repl_exe = lit.util.which('tsuki-repl', config.tsuki_tools_dir)

    if not tsuki_repl_exe:
        return False

    testcode = b'\n'.join([
        b"__global__ void test_func() {}",
        b"test_func<<<1,1>>>();",
        b"extern \"C\" int puts(const char *s);",
        b"puts(cudaGetLastError() ? \"failure\" : \"success\");",
        b"%quit"
    ])
    try:
        tsuki_repl_cmd = subprocess.run([tsuki_repl_exe, '--cuda'],
                                        stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE,
                                        input=testcode)
    except OSError:
        return False

    if tsuki_repl_cmd.returncode == 0:
        if tsuki_repl_cmd.stdout.find(b"success") != -1:
            return True

    return False


skip_tsuki_repl_checks = lit.util.pythonize_bool(
    lit_config.params.get(
        "tsuki_skip_tsuki_repl_checks",
        os.environ.get("TSUKI_LIT_SKIP_TSUKI_REPL_CHECKS", "0"),
    )
)

if not skip_tsuki_repl_checks and have_host_jit_feature_support("jit"):
    config.available_features.add("host-supports-jit")

    if have_host_tsuki_repl_cuda():
        config.available_features.add('host-supports-cuda')
    hosttriple = run_tsuki_repl("--host-jit-triple")
    config.substitutions.append(("%host-jit-triple", hosttriple.strip()))

    if have_host_out_of_process_jit_feature_support():
        config.available_features.add("host-supports-out-of-process-jit")

if config.tsuki_staticanalyzer:
    config.available_features.add("staticanalyzer")
    tools.append("tsuki-check")

    if config.tsuki_staticanalyzer_z3:
        config.available_features.add("z3")
        if config.tsuki_staticanalyzer_z3_mock:
            config.available_features.add("z3-mock")

    check_analyzer_fixit_path = os.path.join(
        config.test_source_root, "Analysis", "check-analyzer-fixit.py"
    )
    config.substitutions.append(
        (
            "%check_analyzer_fixit",
            '"%s" %s' % (config.python_executable, check_analyzer_fixit_path),
        )
    )

    csv2json_path = os.path.join(config.test_source_root, "Analysis", "csv2json.py")
    config.substitutions.append(
        (
            "%csv2json",
            '"%s" %s' % (config.python_executable, csv2json_path),
        )
    )

# TsukiIR support
if config.tsuki_enable_cir:
    config.available_features.add("cir-support")

# SPIRV-Tools validator availability (e.g. built with -DLLVM_INCLUDE_SPIRV_TOOLS_TESTS)
if lit.util.which("spirv-val", config.llvm_tools_dir):
    config.available_features.add("spirv-val")

# SPIRV-Tools availability (e.g. built with -DLLVM_INCLUDE_SPIRV_TOOLS_TESTS)
if config.spirv_tools_tests:
    config.available_features.add("spirv-tools")

llvm_config.add_tool_substitutions(tools, tool_dirs)

config.substitutions.append(
    (
        "%hmaptool",
        "'%s' %s"
        % (
            config.python_executable,
            os.path.join(config.tsuki_src_dir, "utils", "hmaptool", "hmaptool"),
        ),
    )
)

config.substitutions.append(
    (
        "%deps-to-rsp",
        '"%s" %s'
        % (
            config.python_executable,
            os.path.join(config.tsuki_src_dir, "utils", "module-deps-to-rsp.py"),
        ),
    )
)

config.substitutions.append(
    (
        "%scan-deps-filter",
        '"%s" %s'
        % (
            config.python_executable,
            os.path.join(config.tsuki_src_dir, "utils", "scan-deps-filter.py"),
        ),
    )
)

# Determine whether the test target is compatible with execution on the host.
if "aarch64" in config.host_arch:
    config.available_features.add("aarch64-host")

# Some tests are sensitive to whether tsuki is statically or dynamically linked
# to other libraries.
if not (config.build_shared_libs or config.link_llvm_dylib or config.link_tsuki_dylib):
    config.available_features.add("static-libs")

# Plugins (loadable modules)
if config.has_plugins and config.llvm_plugin_ext:
    config.available_features.add("plugins")

if config.tsuki_default_pie_on_linux:
    config.available_features.add("default-pie-on-linux")

# Set available features we allow tests to conditionalize on.
#
if config.tsuki_default_cxx_stdlib != "":
    config.available_features.add(
        "default-cxx-stdlib={}".format(config.tsuki_default_cxx_stdlib)
    )

config.available_features.add("crash-recovery")

# ANSI escape sequences in non-dumb terminal
if platform.system() not in ["Windows"]:
    config.available_features.add("ansi-escape-sequences")

# Capability to print utf8 to the terminal.
# Windows expects codepage, unless Wide API.
if platform.system() not in ["Windows"]:
    config.available_features.add("utf8-capable-terminal")

# Support for libgcc runtime. Used to rule out tests that require
# tsuki to run with -rtlib=libgcc.
if platform.system() not in ["Darwin", "Fuchsia"]:
    config.available_features.add("libgcc")

# Case-insensitive file system


def is_filesystem_case_insensitive():
    os.makedirs(config.test_exec_root, exist_ok=True)
    handle, path = tempfile.mkstemp(prefix="case-test", dir=config.test_exec_root)
    isInsensitive = os.path.exists(
        os.path.join(os.path.dirname(path), os.path.basename(path).upper())
    )
    os.close(handle)
    os.remove(path)
    return isInsensitive


if is_filesystem_case_insensitive():
    config.available_features.add("case-insensitive-filesystem")

# Tests that require the /dev/fd filesystem.
if os.path.exists("/dev/fd/0") and sys.platform not in ["cygwin"]:
    config.available_features.add("dev-fd-fs")

# Set on native MS environment.
if re.match(r".*-(windows-msvc)$", config.target_triple):
    config.available_features.add("ms-sdk")

# [PR8833] LLP64-incompatible tests
if not re.match(
    r"^(aarch64|arm64ec|x86_64).*-(windows-msvc|windows-gnu)$", config.target_triple
):
    config.available_features.add("LP64")

# Tests that are specific to the Apple Silicon macOS.
if re.match(r"^arm64(e)?-apple-(macos|darwin)", config.target_triple):
    config.available_features.add("apple-silicon-mac")

# [PR18856] Depends to remove opened file. On win32, a file could be removed
# only if all handles were closed.
if platform.system() not in ["Windows"]:
    config.available_features.add("can-remove-opened-file")

# Features
known_arches = ["x86_64", "mips64", "ppc64", "aarch64"]
if any(config.target_triple.startswith(x) for x in known_arches):
    config.available_features.add("tsuki-target-64-bits")


def calculate_arch_features(arch_string):
    features = []
    for arch in arch_string.split():
        features.append(arch.lower() + "-registered-target")
    return features


llvm_config.feature_config(
    [
        ("--assertion-mode", {"ON": "asserts"}),
        ("--cxxflags", {r"-D_GLIBCXX_DEBUG\b": "libstdcxx-safe-mode"}),
        ("--targets-built", calculate_arch_features),
    ]
)

if lit.util.which("xmllint"):
    config.available_features.add("xmllint")

if config.enable_backtrace:
    config.available_features.add("backtrace")

if config.enable_threads:
    config.available_features.add("thread_support")

# Add tsuki resource directory as a substitution
if config.tsuki:
    tsuki_resource_dir = subprocess.run(
        [config.tsuki, "-print-resource-dir"], stdout=subprocess.PIPE, text=True
    ).stdout.rstrip()
    config.substitutions.append(("%tsuki-resource-dir", tsuki_resource_dir))

# Check if we should allow outputs to console.
run_console_tests = int(lit_config.params.get("enable_console", "0"))
if run_console_tests != 0:
    config.available_features.add("console")

lit.util.usePlatformSdkOnDarwin(config, lit_config)
macOSSDKVersion = lit.util.findPlatformSdkVersionOnMacOS(config, lit_config)
if macOSSDKVersion is not None:
    config.available_features.add("macos-sdk-" + str(macOSSDKVersion))

if os.path.exists("/etc/gentoo-release"):
    config.available_features.add("gentoo")

if config.enable_shared:
    config.available_features.add("enable_shared")

# Add a vendor-specific feature.
if config.tsuki_vendor_uti:
    config.available_features.add("tsuki-vendor=" + config.tsuki_vendor_uti)

if config.have_llvm_driver:
    config.available_features.add("llvm-driver")

if config.tsuki_enable_cir:
    config.available_features.add("cir-enabled")

if config.use_xcselect:
    config.available_features.add("xcselect")

# Tests that rely on chmod to restrict file permissions (e.g. write-permission
# checks) are unreliable when run as root, since root bypasses file permissions.
def user_is_root():
    # os.getuid() is not available on all platforms
    try:
        if os.getuid() == 0:
            return True
    except:
        pass

    return False


if not user_is_root():
    config.available_features.add("non-root-user")

# Some tests perform deep recursion, which requires a larger pthread stack size
# than the relatively low default of 192 KiB for 64-bit processes on AIX. The
# `AIXTHREAD_STK` environment variable provides a non-intrusive way to request
# a larger pthread stack size for the tests. Various applications and runtime
# libraries on AIX use a default pthread stack size of 4 MiB, so we will use
# that as a default value here.
if "AIXTHREAD_STK" in os.environ:
    config.environment["AIXTHREAD_STK"] = os.environ["AIXTHREAD_STK"]
elif platform.system() == "AIX":
    config.environment["AIXTHREAD_STK"] = "4194304"

# Some tools support an environment variable "OBJECT_MODE" on AIX OS, which
# controls the kind of objects they will support. If there is no "OBJECT_MODE"
# environment variable specified, the default behaviour is to support 32-bit
# objects only. In order to not affect most test cases, which expect to support
# 32-bit and 64-bit objects by default, set the environment variable
# "OBJECT_MODE" to "any" by default on AIX OS.

if "system-aix" in config.available_features:
   config.substitutions.append(("llvm-nm", "env OBJECT_MODE=any llvm-nm"))
   config.substitutions.append(("llvm-ar", "env OBJECT_MODE=any llvm-ar"))
   config.substitutions.append(("llvm-ranlib", "env OBJECT_MODE=any llvm-ranlib"))

# It is not realistically possible to account for all options that could
# possibly be present in system and user configuration files, so disable
# default configs for the test runs.
config.environment["TSUKI_NO_DEFAULT_CONFIG"] = "1"

if lit_config.update_tests:
    import sys
    import os

    utilspath = os.path.join(config.llvm_src_root, "utils")
    sys.path.append(utilspath)
    from update_any_test_checks import utc_lit_plugin

    lit_config.test_updaters.append(utc_lit_plugin)
