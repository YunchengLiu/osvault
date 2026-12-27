# osvault

osvault is a lightweight C++23 library for native protected storage through Windows
Credential Manager, macOS Keychain, and Linux Secret Service. It provides a direct
binary key-value interface for small data.

- Read, replace, and erase binary values, including embedded zeros and empty data.
- Named vaults, persistent entries, key and vault enumeration, and per-vault cleanup.
- Use throwing operations or inspect failures with `std::error_code` and `std::expected`.
- Non-interactive access without authorization or unlock prompts.
- [Python bindings](#python) for CPython 3.12+.

## Usage

### C++

```cpp
#include <cstddef>
#include <print>
#include <vector>
#include <osvault/osvault.h>

int main() {
    // Entries are grouped by this name and persist across runs
    osvault::vault storage{"osvault-example"};

    // Values preserve embedded zero bytes
    std::vector const value{std::byte{0x12}, std::byte{0}, std::byte{0xFF}};
    storage.write("token", value); // Creates or replaces this key

    // A missing key throws std::system_error
    auto const restored = storage.read("token");
    std::println("Read {} bytes", restored.size());

    bool const removed = storage.erase("token"); // False if already absent
    std::println("Removed: {}", removed);
}
```

#### Error handling

`read` and `write` throw `std::system_error` on operation failure. Use their
`try_` counterparts to inspect the error instead. This snippet reuses `storage`
and `value` inside `main`:

```cpp
if (auto const error = storage.try_write("token", value)) {
    std::println("Write failed: {}", error.message());
    return 1;
}

if (auto const result = storage.try_read("token"); result) {
    std::println("Read {} bytes", result->size());
} else {
    std::println("Read failed: {}", result.error().message());
    return 1;
}
```

#### Vault management

Enumerate names with stored entries, or clear a vault by name. An empty vault
does not appear in the results. Both functions also have `try_` counterparts.
Use `storage.get_keys()` to list keys within a vault.

```cpp
for (auto const& name : osvault::enumerate()) {
    std::println("Vault: {}", name);
}
osvault::clear("osvault-example"); // Removes all entries in this vault
```

See the [public header](osvault/osvault.h) for the complete C++ API contract.

### Python

Install osvault from PyPI or [build it from source](#python-package).
Wheels are available for Windows x64 and macOS ARM64. On Linux, pip builds
from source using a C++23 toolchain and development headers for Python,
[libsecret and GIO](#platform-setup).

```sh
python -m pip install osvault
```

```python
import osvault

storage = osvault.vault("osvault-example")
storage.write("token", b"\x12\x00\xff")
storage.write("refresh_token", b"\x34\x56")

restored = storage.read("token")
print(f"Read {len(restored)} bytes")
print("Keys:", storage.get_keys())
print("Vaults:", osvault.enumerate())  # Only nonempty vaults

storage.erase("token")  # Returns False if already absent
osvault.clear("osvault-example")  # Removes the remaining entries
```

The Python bindings do not expose the C++ `try_` variants. Reading a missing
key raises `KeyError`. Invalid names and keys raise `ValueError`, and storage
failures raise `OSError`.

## Concurrency

Operations are synchronous. Callers must serialize storage access within the
same user storage context, including across vault objects, threads, and processes.
On macOS, also coordinate direct Keychain calls that share its process-wide
interaction setting.

## Limits

- Names and keys are case-sensitive, nonempty UTF-8 byte strings without null bytes.
- Names and keys are metadata, not secrets; vault names do not provide application isolation.
- `max_key_size()` and `max_value_size()` report byte limits. `SIZE_MAX` means
  no known fixed limit; native storage may still reject large inputs.
- Operations that require user interaction report an error.
- **macOS** requires an existing default file-based Keychain.
- **Linux** requires a session D-Bus and an unlocked default Secret Service
  collection.

## Build from source

Both builds require CMake 3.28+, Ninja, and a compiler and standard library
with C++23 support. Run the commands below from the repository root.

### Platform setup

- **Windows:** MSVC or clang-cl with the Windows SDK in an x64 Visual Studio
  developer shell.
- **macOS:** Xcode or Command Line Tools. For standalone LLVM, put its
  `clang++` first on `PATH`.
- **Linux:** install pkg-config, libsecret 0.18+, and GIO 2.48+ development files.
  On Debian/Ubuntu:

  ```sh
  sudo apt update
  sudo apt install pkg-config libsecret-1-dev libglib2.0-dev
  ```

  Use libstdc++ from GCC 15 or later, or libc++ with matching libc++abi, LLD,
  compiler-rt, and LLVM libunwind.

### C++ library

Choose a [preset](CMakePresets.json) for your toolchain with `cmake --list-presets`.

```sh
cmake --preset "<preset-name>"
cmake --build --preset "<preset-name>"
```

The library is static by default. Configure with `-DBUILD_SHARED_LIBS=ON` for
a shared library or `-DOSVAULT_BUILD_TESTING=OFF` to skip building tests.

#### Install and package

Use the same preset to install locally or create a ZIP for distribution.

```sh
cmake --build --preset "<preset-name>" --target install
cmake --build --preset "<preset-name>" --target package
```

`install` writes the library, headers, and CMake package to
`build/<preset-name>/install/`. `package` bundles the same files in
`build/<preset-name>/package/` and can run independently of `install`.

#### CMake integration

Set `CMAKE_PREFIX_PATH` to the absolute path of the installation or extracted
package when configuring your application. Link against `osvault::osvault`.

```cmake
find_package(osvault CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE osvault::osvault)
```

Use matching build configurations and C++ standard libraries for osvault and the application.

For source integration, replace `find_package` with
`add_subdirectory(path/to/osvault EXCLUDE_FROM_ALL)` and link the same target.

### Python package

The [Python build](python/CMakeLists.txt) also requires CPython 3.12+ with
development headers. It compiles the C++ library, links it statically into
the extension, and generates type stubs.

```sh
# Install directly from source
python -m pip install .

# Or build a wheel for distribution
python -m pip wheel . -w build/wheel
```

## Test

Standalone builds enable tests by default. CMake fetches doctest using Git.
To include Python tests, activate the environment with `osvault` installed
and configure with `-DOSVAULT_TEST_PYTHON=ON`.

- **Windows:** PowerShell (`pwsh` or `powershell`).
- **Linux:** GNOME Keyring, D-Bus tools, `busctl`, and `jq`. On Debian/Ubuntu:

  ```sh
  sudo apt install gnome-keyring dbus-daemon dbus-bin systemd jq
  ```

  Cleanup also requires `pgrep` and `pkill` with `--env` support. If the
  distribution's procps lacks this option, build a newer version and put those
  tools on `PATH`. See the procps build steps in the
  [CI setup script](.github/scripts/setup-linux.sh) for an example.

After building, use CTest to run tests and manage storage setup and cleanup:

```sh
ctest --preset "<preset-name>"
```

Linux and macOS tests use private storage; Windows tests use the current user's
Credential Manager. Run one CTest instance at a time; tests reserve the
`osvault-tests/` groups.

For interrupted runs, stop remaining test processes before using the cleanup
scripts for [Windows](tests/windows/cleanup.ps1), [Linux](tests/linux/cleanup.sh),
or [macOS](tests/macos/cleanup.sh).
