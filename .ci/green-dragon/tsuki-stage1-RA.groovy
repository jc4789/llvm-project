branchName = 'main'

library identifier: "zorg-shared-lib@${branchName}",
        retriever: modernSCM([
            $class: 'GitSCMSource',
            remote: "https://github.com/llvm/llvm-zorg.git",
            credentialsId: scm.userRemoteConfigs[0].credentialsId
        ])

tsukiPipeline(
    jobName: env.JOB_NAME,
    zorgBranch: branchName,
    buildConfig: [
        stage: 1,
        build_type: 'cmake',
        cmake_type: 'RelWithDebInfo',
        assertions: true,
        projects: 'tsuki;tsuki-tools-extra',
        runtimes: 'compiler-rt',
        timeout: 120,
        incremental: false,
        skipTrigger: env.BRANCH_NAME?.startsWith('release/') ?: false
    ],
    testConfig: [
        test_type: 'testlong',
        timeout: 120,
        junit_patterns: [
            "tsuki-build/**/testresults.xunit.xml"
        ]
    ],
    triggeredJobs: [
        'llvm.org/tsuki-stage2-cmake-RgSan_relay',
        'llvm.org/tsuki-stage2-Rthinlto_relay',
        'llvm.org/relay-lnt-ctmark',
        'llvm.org/relay-test-suite-verify-machineinstrs'
    ]
)
