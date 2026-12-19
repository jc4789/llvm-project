set(LLVM_LINK_COMPONENTS
  Support
  TargetParser
  FrontendOpenMP
  )

find_first_existing_vc_file("${LLVM_MAIN_SRC_DIR}" llvm_vc)
find_first_existing_vc_file("${TSUKI_SOURCE_DIR}" tsuki_vc)

# The VC revision include that we want to generate.
set(version_inc "${CMAKE_CURRENT_BINARY_DIR}/VCSVersion.inc")

set(generate_vcs_version_script "${LLVM_CMAKE_DIR}/GenerateVersionFromVCS.cmake")

if(llvm_vc AND LLVM_APPEND_VC_REV)
  set(llvm_source_dir ${LLVM_MAIN_SRC_DIR})
endif()
if (LLVM_VC_REPOSITORY AND LLVM_VC_REVISION)
  set(llvm_source_dir ${LLVM_SOURCE_DIR})
  set(llvm_vc_repository ${LLVM_VC_REPOSITORY})
  set(llvm_vc_revision ${LLVM_VC_REVISION})
endif()
if(tsuki_vc AND LLVM_APPEND_VC_REV)
  set(tsuki_source_dir ${TSUKI_SOURCE_DIR})
endif()
if (TSUKI_VC_REPOSITORY AND TSUKI_VC_REVISION)
  set(tsuki_source_dir ${TSUKI_SOURCE_DIR})
  set(tsuki_vc_repository ${TSUKI_VC_REPOSITORY})
  set(tsuki_vc_revision ${TSUKI_VC_REVISION})
endif()

# Create custom target to generate the VC revision include.
add_custom_command(OUTPUT "${version_inc}"
  DEPENDS "${llvm_vc}" "${tsuki_vc}" "${generate_vcs_version_script}"
  COMMAND ${CMAKE_COMMAND} "-DNAMES=\"LLVM;TSUKI\""
                           "-DLLVM_SOURCE_DIR=${llvm_source_dir}"
                           "-DTSUKI_SOURCE_DIR=${tsuki_source_dir}"
                           "-DTSUKI_VC_REPOSITORY=${tsuki_vc_repository}"
                           "-DTSUKI_VC_REVISION=${tsuki_vc_revision}"
                           "-DHEADER_FILE=${version_inc}"
                           "-DLLVM_VC_REPOSITORY=${llvm_vc_repository}"
                           "-DLLVM_VC_REVISION=${llvm_vc_revision}"
                           "-DLLVM_FORCE_VC_REVISION=${LLVM_FORCE_VC_REVISION}"
                           "-DLLVM_FORCE_VC_REPOSITORY=${LLVM_FORCE_VC_REPOSITORY}"
                           -P "${generate_vcs_version_script}")

# Mark the generated header as being generated.
set_source_files_properties("${version_inc}"
  PROPERTIES GENERATED TRUE
             HEADER_FILE_ONLY TRUE)

# NDEP のパスの名前の規則と同一の判定は、ストアのコード（Nocturne の木の
# common/store/names.c）で行う。ストアの見出しは互いを common からの名前で取り込む。
set(nocturne_store_names "${NOCTURNE_OS_DIR}/common/store/names.c")
set_source_files_properties(NocturneDependencies.cpp "${nocturne_store_names}"
  PROPERTIES INCLUDE_DIRECTORIES "${NOCTURNE_OS_DIR}/common")
set_source_files_properties("${nocturne_store_names}"
  PROPERTIES COMPILE_OPTIONS "-std=c23")

if(TSUKI_VENDOR)
  set_source_files_properties(Version.cpp
    PROPERTIES COMPILE_DEFINITIONS "TSUKI_VENDOR=\"${TSUKI_VENDOR} \"")
endif()

add_tsuki_library(tsukiBasic
  ASTSourceDescriptor.cpp
  Attributes.cpp
  AtomicLineLogger.cpp
  Builtins.cpp
  CLWarnings.cpp
  CharInfo.cpp
  CodeGenOptions.cpp
  Cuda.cpp
  DarwinSDKInfo.cpp
  Diagnostic.cpp
  DiagnosticIDs.cpp
  DiagnosticOptions.cpp
  ExpressionTraits.cpp
  FileEntry.cpp
  FileManager.cpp
  IdentifierTable.cpp
  ImplementationNames.cpp
  LangOptions.cpp
  LangStandards.cpp
  MakeSupport.cpp
  Module.cpp
  NocturneDependencies.cpp
  NocturneDiagnostics.cpp
  ObjCRuntime.cpp
  OffloadArch.cpp
  OpenCLOptions.cpp
  OpenMPKinds.cpp
  OperatorPrecedence.cpp
  ParsedAttrInfo.cpp
  ProfileList.cpp
  NoSanitizeList.cpp
  SanitizerSpecialCaseList.cpp
  Sanitizers.cpp
  Sarif.cpp
  SimpleTypoCorrection.cpp
  SourceLocation.cpp
  SourceManager.cpp
  SourceMgrAdapter.cpp
  Stack.cpp
  StackExhaustionHandler.cpp
  TargetID.cpp
  TargetInfo.cpp
  Targets.cpp
  Targets/AArch64.cpp
  Targets/AMDGPU.cpp
  Targets/ARC.cpp
  Targets/ARM.cpp
  Targets/AVR.cpp
  Targets/BPF.cpp
  Targets/CSKY.cpp
  Targets/DirectX.cpp
  Targets/Hexagon.cpp
  Targets/Lanai.cpp
  Targets/LoongArch.cpp
  Targets/M68k.cpp
  Targets/MSP430.cpp
  Targets/Mips.cpp
  Targets/NVPTX.cpp
  Targets/OSTargets.cpp
  Targets/PPC.cpp
  Targets/RISCV.cpp
  Targets/SPIR.cpp
  Targets/Sparc.cpp
  Targets/SystemZ.cpp
  Targets/TCE.cpp
  Targets/VE.cpp
  Targets/WebAssembly.cpp
  Targets/X86.cpp
  Targets/XCore.cpp
  Targets/Xtensa.cpp
  TokenKinds.cpp
  TypeTraits.cpp
  Version.cpp
  Warnings.cpp
  XRayInstr.cpp
  XRayLists.cpp
  ${nocturne_store_names}
  ${version_inc}

  DEPENDS
  omp_gen
  TsukiDriverOptions
  # These generated headers are included transitively.
  target_parser_gen
  )

target_link_libraries(tsukiBasic
  PRIVATE
  ${LLVM_ATOMIC_LIB}
)
