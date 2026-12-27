# Desktop build measurements

Measured on GT4 `d7c70f37` with its GT3 submodule at `91905059`. Both builds used the same patched SDL 3.4.22, glslang 16.6.0, Speex 1.2.1 and remaining pinned sources. The GT4 top-level project includes GT3's dependency script and defines its own targets. These changes need no engine update.

## Results

Elapsed seconds on arm64 macOS with Apple Clang 21, CMake 4.3.3, Ninja 1.13.2, ten jobs and ccache 4.14.4. The last four columns are ccache calls. These are single local measurements. The first updated build overlapped a separate GT3 verification, so treat small differences, especially for cold builds and edits, as noise.

| Case | Version | Configure | Objects | Link | CTest | Direct | Preprocessed | Miss | Uncacheable |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Cold | Before | 30.68 | 241.87 | 3.03 | 1.46 | 0 | 5 | 1099 | 267 |
| Cold | After | 32.62 | 241.41 | 2.97 | 1.39 | 0 | 0 | 1388 | 0 |
| Fresh, warm | Before | 30.57 | 17.37 | 2.63 | 1.30 | 1103 | 0 | 1 | 267 |
| Fresh, warm | After | 29.35 | 5.66 | 2.69 | 1.32 | 1387 | 0 | 1 | 0 |
| Other worktree | Before | 30.11 | 25.47 | 2.77 | 1.36 | 856 | 246 | 2 | 267 |
| Other worktree | After | 29.85 | 6.19 | 2.83 | 1.29 | 1386 | 0 | 2 | 0 |
| Source edit | Before | — | 1.52 | 2.39 | 1.29 | 0 | 0 | 3 | 0 |
| Source edit | After | — | 1.47 | 2.37 | 1.38 | 0 | 0 | 2 | 0 |
| Header edit | Before | — | 29.27 | 2.46 | 1.33 | 0 | 5 | 79 | 0 |
| Header edit | After | — | 29.61 | 2.44 | 1.34 | 0 | 0 | 79 | 0 |

All no-disc CTest runs passed. The test binary listed the same 1,290 cases before and after. The desktop target set was `gt4r gt4tool gt4r_tests`. The separate `gt4r_diff` executable is a developer target, so its savings are excluded from the table.

### What changed

| Focused build | Before | After | Observation |
| --- | ---: | ---: | --- |
| SDL and glslang with an empty cache | 13.05 s | 19.68 s | Removing the two PCHs makes the first fill slower |
| SDL and glslang with a warm cache | 12.80 s | 2.77 s | 267 PCH fallbacks fell to zero |
| Objective-C and Objective-C++, warm | 2.22 s | 0.71 s | 24 SDL files and the Metal probe now hit directly. The first fill took 3.68 s |
| Test files in a second worktree | 7.98 s | 2.18 s | 189 preprocessed hits became direct. Only the identity test reads a checkout-relative fixture |
| Shared UI, empty cache | 3.67 s | 2.51 s | Six files now compile once for the game and tests |
| Comparison tool and tests together, empty cache | 12.85 s | 11.67 s | 47 checks and four interpreter files now compile once. Previously 51 of the 102 calls hit only after preprocessing |
| Unchanged configure | 29.85 s | 1.13 s | Fresh directory versus the same configured worktree |

The PCH trial rebuilt just the 290 SDL and glslang objects with the original C and C++ launchers. Verbose statistics identified every uncacheable call as `Could not use precompiled header`. Two parser files still required preprocessing. With the same glslang release on Ubuntu 24.04 arm64 and ccache 4.9.1, their relative line directives caused two `bad_input_file` fallbacks. In a separate GT3 trial the two-object warm rebuild took 13.60 s before and 0.035 s after staging the three real parser files at the paths Ninja resolves. The combined GT4 result includes this fix.

The source edit saved one compilation and the header edit saved five. Neither showed a reliable elapsed-time change. An unchanged Ninja build took 0.67 s.

The game still needs SDL, the compression libraries, Speex and the shader compilers. Keep the platform probes and reuse a configured tree for local work. Substituting a system SDL or turning off shader mods would change the build. Only ccache launchers select the PCH change. Release builds keep upstream PCHs, existing dependency pins and test switches.

With tests off and a macOS 12 deployment target, the game and tool command lists and install scripts matched byte for byte. Verified generation with C-only and C++-only launchers, shared SDL, tests without tools and shader mods disabled. The comparison executable also linked. This checks the build graph, without signing or cross-platform package testing.

Tourist Trophy configures GT4 with tools and tests off, supplies a separate GT3 checkout and replaces some UI sources. With compatible build scripts it can use the ccache changes. It should continue compiling its own overlays. Sharing GT4's test objects does not benefit that build.

### Repeating the measurements

Use two disposable worktrees of the same revision with the pinned engine submodule initialized in each, the same relative `build` directory and a private cache per variant. Start cold with an empty cache, then recreate the build directory at the same path, then build in the second worktree with the first tree's cache. Reset statistics before each build. Never clear a shared cache for this experiment. For the two incremental runs, keep the first tree's warm build. Append `static_assert(sizeof(char) == 1);` first to `engine/gt3r/src/app/ui.cpp`, then to `engine/gt3r/src/app/ui.h` with the first edit still in place. This changes preprocessor input without changing behavior. Restore both files afterwards.

For each fresh configuration, use Ninja Release, `-DGT3R_FETCH_SDL=ON` and both `-DCMAKE_C_COMPILER_LAUNCHER=ccache` and `-DCMAKE_CXX_COMPILER_LAUNCHER=ccache`. For the updated Apple check export `CMAKE_OBJC_COMPILER_LAUNCHER=ccache` and `CMAKE_OBJCXX_COMPILER_LAUNCHER=ccache` before configuring. Point `CCACHE_BASEDIR` at the current worktree, set `CCACHE_COMPILERCHECK=content` and `CCACHE_MAXSIZE=1G`. Keep directory hashing enabled and sloppiness empty. For offline timings point `FETCHCONTENT_SOURCE_DIR_<NAME>` at identical, already prepared dependency sources, including the platform's SDL patches. The overrides skip FetchContent patching. Keep downloads out of configure timings.

Time CMake configuration separately. Run the equivalent of the following from the build directory in Bash. The first Ninja invocation builds the object prerequisites, including code generation and generated headers. The second archives the libraries, links the executables and runs post-build checks. Verify the second log has no compilation. The two invocations each run the normal build-info check. Do not sum parallel Ninja edge times as elapsed time.

```bash
set -e
targets=(gt4r gt4tool gt4r_tests)
ccache -z
objects=()
while IFS= read -r object; do objects+=("$object"); done < <(ninja -t inputs "${targets[@]}" | grep '[.]o$')
time ninja -j10 "${objects[@]}"
time ninja -j10 "${targets[@]}"
ccache -sv
time ctest -C Release --output-on-failure
```
