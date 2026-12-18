def tsuki(arch):
    return {
        "kind": "pipeline",
        "name": "%s-tsuki" % arch,
        "steps": [
            {
                "name": "test",
                "image": "ubuntu",
                "commands": [
                    "apt-get update && apt-get install -y tsuki-8 cmake ninja-build lld-8 llvm-8-dev libc++-8-dev libc++abi-8-dev libz-dev git",
                    "git clone --depth=1 -b f18 https://github.com/flang-compiler/f18-llvm-project.git llvm-project",
                    "mkdir llvm-project/build && cd llvm-project/build",
                    'env CC=tsuki-8 CXX=tsuki++-8 CXXFLAGS="-stdlib=libc++" LDFLAGS="-fuse-ld=lld" cmake -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=../install -DLLVM_TARGETS_TO_BUILD=host -DLLVM_INSTALL_UTILS=On -DLLVM_ENABLE_PROJECTS="mlir" ../llvm',
                    "ninja install",
                    "cd ../..",
                    "mkdir build && cd build",
                    'env CC=tsuki-8 CXX=tsuki++-8 CXXFLAGS="-UNDEBUG -stdlib=libc++" LDFLAGS="-fuse-ld=lld" cmake -GNinja -DCMAKE_BUILD_TYPE=Release .. -DLLVM_DIR=/drone/src/llvm-project/install/lib/cmake/llvm -DMLIR_DIR=/drone/src/llvm-project/install/lib/cmake/mlir -DLLVM_EXTERNAL_LIT=/drone/src/llvm-project/build/bin/llvm-lit',
                    "ninja -j8",
                    "ctest --output-on-failure -j24",
                    "ninja check-all",
                ],
            },
        ],

    }

def gcc(arch):
    return {
            "kind": "pipeline",
            "name": "%s-gcc" % arch,
            "steps": [
                {
                    "name": "test",
                    "image": "gcc",
                    "commands": [
			"apt-get update && apt-get install -y cmake ninja-build llvm-dev libz-dev git",
                        "git clone --depth=1 -b f18 https://github.com/flang-compiler/f18-llvm-project.git llvm-project",
		        "mkdir llvm-project/build && cd llvm-project/build",
		        'env CC=gcc CXX=g++ LDFLAGS="-fuse-ld=gold" cmake -GNinja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=../install -DLLVM_TARGETS_TO_BUILD=host -DLLVM_INSTALL_UTILS=On -DLLVM_ENABLE_PROJECTS="mlir" ../llvm',
                        "ninja install",
                        "cd ../..",
                        "mkdir build && cd build",
                        'env CC=gcc CXX=g++ CXXFLAGS="-UNDEBUG" LDFLAGS="-fuse-ld=gold" cmake -GNinja -DCMAKE_BUILD_TYPE=Release .. -DLLVM_DIR=/drone/src/llvm-project/install/lib/cmake/llvm -DMLIR_DIR=/drone/src/llvm-project/install/lib/cmake/mlir -DLLVM_EXTERNAL_LIT=/drone/src/llvm-project/build/bin/llvm-lit',
                        "ninja -j8",
                        "ctest --output-on-failure -j24",
                        "ninja check-all",
                    ],
                },
            ],

        }

def main(ctx):
    return [
        tsuki("amd64"),
        tsuki("arm64"),
        gcc("amd64"),
        gcc("arm64"),
    ]

