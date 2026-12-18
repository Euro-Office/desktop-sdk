# desktop-sdk unit tests

GoogleTest suites registered with CTest, following the same setup as core
(see `core/TESTING.md`). They are off by default and enabled with
`-DEO_BUILD_TESTS=ON`.

The SDK is normally built as part of desktop-apps
(`desktop-apps/win-linux/CMakeLists.txt`), which sets `EO_BUILD_TESTS` for
both projects. See `desktop-apps/win-linux/tests/README.md` for how to run
them. The Linux docker build runs them on every build.

## Running them without CEF

`.github/workflows/unit-tests.yml` runs every suite on pull requests and main
through `ci/CMakeLists.txt`, which needs neither CEF nor a core build: core
(next to desktop-sdk) comes as a prebuilt package and Qt from the system.

```bash
python3 ../core/scripts/core_package.py fetch --core ../core --platform linux-amd64 --product desktop --dest core-package
cmake -S ChromiumBasedEditors/lib/tests/ci -B build -G Ninja -DEO_BUILD_TESTS=ON -DEO_CORE_PREBUILT_DIR=$PWD/core-package
cmake --build build && ctest --test-dir build --output-on-failure
```

The core checkout must be a commit that has a package (the workflow picks the
newest recent one).

## Adding a suite

1. Add `<name>_test.cpp` here.
2. Register it in `CMakeLists.txt` with `add_core_gtest()`, passing
   `GTEST_MAIN` unless the suite has its own `main()`.
3. List what it links in `LIBS`. Suites don't link `ascdocumentscore` itself,
   so they run without a browser engine: add the SDK sources under test that
   don't need CEF to `SOURCES` (`${SDK_SRC}/<file>.cpp`), as core's suites
   do, and link the core libraries they use.

`setup_test.cpp` only checks the test setup itself (GoogleTest, core kernel
loading at run time) and is the minimal example.
