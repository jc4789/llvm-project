/* This generated file is for internal use. Do not include it from headers. */

#ifdef TSUKI_CONFIG_H
#error config.h can only be included once
#else
#define TSUKI_CONFIG_H

/* Bug report URL. */
#define BUG_REPORT_URL "${BUG_REPORT_URL}"

/* Default to -fPIE and -pie on Linux. */
#cmakedefine01 TSUKI_DEFAULT_PIE_ON_LINUX

/* Default linker to use. */
#define TSUKI_DEFAULT_LINKER "${TSUKI_DEFAULT_LINKER}"

/* Default C++ stdlib to use. */
#define TSUKI_DEFAULT_CXX_STDLIB "${TSUKI_DEFAULT_CXX_STDLIB}"

/* Default runtime library to use. */
#define TSUKI_DEFAULT_RTLIB "${TSUKI_DEFAULT_RTLIB}"

/* Default unwind library to use. */
#define TSUKI_DEFAULT_UNWINDLIB "${TSUKI_DEFAULT_UNWINDLIB}"

/* Default objcopy to use */
#define TSUKI_DEFAULT_OBJCOPY "${TSUKI_DEFAULT_OBJCOPY}"

/* Default OpenMP runtime used by -fopenmp. */
#define TSUKI_DEFAULT_OPENMP_RUNTIME "${TSUKI_DEFAULT_OPENMP_RUNTIME}"

/* Default architecture for SystemZ. */
#define TSUKI_SYSTEMZ_DEFAULT_ARCH "${TSUKI_SYSTEMZ_DEFAULT_ARCH}"

/* Multilib basename for libdir. */
#define TSUKI_INSTALL_LIBDIR_BASENAME "${TSUKI_INSTALL_LIBDIR_BASENAME}"

/* Relative directory for resource files */
#define TSUKI_RESOURCE_DIR "${TSUKI_RESOURCE_DIR}"

/* Directories tsuki will search for headers */
#define C_INCLUDE_DIRS "${C_INCLUDE_DIRS}"

/* Directories tsuki will search for configuration files */
#cmakedefine TSUKI_CONFIG_FILE_SYSTEM_DIR "${TSUKI_CONFIG_FILE_SYSTEM_DIR}"
#cmakedefine TSUKI_CONFIG_FILE_USER_DIR "${TSUKI_CONFIG_FILE_USER_DIR}"

/* Default <path> to all compiler invocations for --sysroot=<path>. */
#define DEFAULT_SYSROOT "${DEFAULT_SYSROOT}"

/* Directory where gcc is installed. */
#define GCC_INSTALL_PREFIX "${GCC_INSTALL_PREFIX}"

/* Define if we have libxml2 */
#cmakedefine TSUKI_HAVE_LIBXML ${TSUKI_HAVE_LIBXML}

/* Define if we have sys/resource.h (rlimits) */
#cmakedefine TSUKI_HAVE_RLIMITS ${TSUKI_HAVE_RLIMITS}

/* Define if we have dlfcn.h */
#cmakedefine TSUKI_HAVE_DLFCN_H ${TSUKI_HAVE_DLFCN_H}

/* Define if dladdr() is available on this platform. */
#cmakedefine TSUKI_HAVE_DLADDR ${TSUKI_HAVE_DLADDR}

/* Linker version detected at compile time. */
#cmakedefine HOST_LINK_VERSION "${HOST_LINK_VERSION}"

/* pass --build-id to ld */
#cmakedefine ENABLE_LINKER_BUILD_ID

/* enable x86 relax relocations by default */
#cmakedefine01 ENABLE_X86_RELAX_RELOCATIONS

/* Enable IEEE binary128 as default long double format on PowerPC Linux. */
#cmakedefine01 PPC_LINUX_DEFAULT_IEEELONGDOUBLE

/* Enable each functionality of modules */
#cmakedefine01 TSUKI_ENABLE_OBJC_REWRITER
#cmakedefine01 TSUKI_ENABLE_STATIC_ANALYZER

/* Spawn a new process tsuki.exe for the CC1 tool invocation, when necessary */
#cmakedefine01 TSUKI_SPAWN_CC1

/* Whether CIR is built into Tsuki */
#cmakedefine01 TSUKI_ENABLE_CIR

/* Whether to use xcselect to find the macOS SDK */
#cmakedefine TSUKI_USE_XCSELECT

/* Policy to use for xcselect */
#cmakedefine TSUKI_XCSELECT_HOST_SDK_POLICY ${TSUKI_XCSELECT_HOST_SDK_POLICY}


/* Enable the experimental new constant interpreter by default */
#cmakedefine01 TSUKI_USE_EXPERIMENTAL_CONST_INTERP

#endif
