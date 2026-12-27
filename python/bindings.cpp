#include <osvault/osvault.h>

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>      // IWYU pragma: keep
#include <nanobind/stl/string_view.h> // IWYU pragma: keep
#include <nanobind/stl/vector.h>      // IWYU pragma: keep

#include <pybuffer.h>
#include <pyerrors.h>

#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#endif

namespace nb = nanobind;
using nb::literals::operator""_a;
using osvault::vault;

namespace {
    void translate_error(std::exception_ptr const& exception, void* /* payload */) {
        try {
            // Let nanobind's remaining translators handle exceptions other than std::system_error.
            std::rethrow_exception(exception);
        } catch (std::system_error const& failure) {
            auto const& error = failure.code();
            if (error == std::make_error_code(std::errc::invalid_argument)) {
                PyErr_SetString(PyExc_ValueError, "Invalid vault name or key.");
#ifdef _WIN32
            } else if (error.category() == std::system_category()) {
                PyErr_SetFromWindowsErr(error.value());
#endif
            } else if (error.category() == std::generic_category()) {
                PyErr_SetObject(PyExc_OSError, nb::make_tuple(error.value(), error.message()).ptr());
            } else {
                // Keychain and GLib domain codes are not errno values.
                PyErr_SetString(PyExc_OSError, error.message().c_str());
            }
        }
    }

    nb::bytes read_bytes(vault const& storage, std::string_view const key) {
        auto const result = storage.try_read(key);
        if (result) {
            // Copy the vector's contents once so the Python bytes object owns its data.
            return nb::bytes(result->data(), result->size());
        }
#ifdef _WIN32
        // WinCred reports a missing credential as ERROR_NOT_FOUND in the Windows system category.
        auto const missing = std::error_code(ERROR_NOT_FOUND, std::system_category());
#else
        auto const missing = std::errc::no_such_file_or_directory;
#endif
        if (result.error() == missing) {
            // Python supplies null-terminated UTF-8 and the vault has validated the key.
            throw nb::key_error(key.data());
        }
        throw std::system_error(result.error());
    }

    void write_bytes(vault& storage, std::string_view const key, nb::handle const value) {
        Py_buffer view;
        if (PyObject_GetBuffer(value.ptr(), &view, PyBUF_SIMPLE) < 0) {
            throw nb::python_error();
        }
        // The export keeps the storage alive but does not prevent concurrent writes.
        std::unique_ptr<Py_buffer, decltype(&PyBuffer_Release)> const guard{&view, &PyBuffer_Release};
        storage.write(key, {static_cast<std::byte const*>(view.buf), static_cast<std::size_t>(view.len)});
    }
} // namespace

NB_MODULE(_osvault, m) {
    nb::register_exception_translator(&translate_error);

    nb::class_<vault>(m, "vault", R"doc(An access handle for interacting with the OS's native protected storage

A vault stores key-value entries
The key is a case-sensitive string and the value is a sequence of bytes
The vault name groups related entries together

Names and keys are nonempty strings without null characters
Their UTF-8 encodings are compared byte for byte without normalization
Values may be empty
Names and keys are metadata and are not protected as secrets
Vault names do not provide authorization boundaries between applications

Entries are stored in the current user's native storage context
Destroying the vault object or exiting the writing process does not remove them

Storage operations are synchronous and do not display authorization or unlock prompts
An operation that requires interaction raises OSError
Linux requires an existing, unlocked default Secret Service collection
macOS uses the existing default file-based Keychain
Access depends on its lock state and item ACLs
On Linux and macOS, a missing default collection or Keychain raises OSError with errno.ENODEV

Callers must serialize storage operations within the same user storage context
across objects, threads and processes
Unsynchronized concurrent access has undefined behavior
On macOS, also coordinate direct Keychain calls that use the process-wide interaction policy
)doc")
        .def_ro_static("default_name", &vault::default_name, "The default vault name")
        .def(nb::init<std::string>(), "name"_a = std::string(vault::default_name), R"doc(Create a vault with the given or default name

Raise ValueError if the name is empty or contains a null character
)doc")
        .def("name", &vault::name, "Get the name of the vault")
        .def("max_key_size", &vault::max_key_size, R"doc(Get the maximum key length in bytes on the current native platform

Return zero if the vault name leaves no room for a key
A result of 2 * sys.maxsize + 1 means there is no known fixed limit
Operations may still reject large inputs
)doc")
        .def("max_value_size", &vault::max_value_size, R"doc(Get the maximum value size in bytes on the current native platform

A result of 2 * sys.maxsize + 1 means there is no known fixed limit
Operations may still reject large inputs
)doc")
        .def("read", &read_bytes, "key"_a, R"doc(Read the value for a key as bytes

Raise ValueError for an invalid key, KeyError if the key is absent, or OSError if the operation fails
)doc")
        .def(
            "write", &write_bytes, "key"_a, "value"_a, nb::sig("def write(self, key: str, value: collections.abc.Buffer) -> None"),
            R"doc(Store a value for a key, replacing any existing value

The value is borrowed as raw bytes from a C-contiguous buffer
Do not modify the buffer until write returns
Raise ValueError for an invalid key or OSError if the operation fails
)doc"
        )
        .def("erase", &vault::erase, "key"_a, R"doc(Remove a key and its value

Return True if removed or False if already absent
Raise ValueError for an invalid key or OSError if the operation fails
)doc")
        .def("get_keys", &vault::get_keys, R"doc(List keys in this vault

Raise OSError if the operation fails
)doc")
        .def("clear", &vault::clear, R"doc(Remove all entries from this vault

Raise OSError if the operation fails
Some entries may already have been removed
Retry with this object or another vault with the same name in the same storage context
)doc");

    m.def("enumerate", &osvault::enumerate, R"doc(List names of vaults that contain entries

Use the same storage scope, interaction policy and serialization requirements as vault
Constructing a vault alone does not make its name appear in the result
Return distinct names of vaults containing valid osvault records in unspecified order
Raise OSError if the operation fails
)doc");
    m.def("clear", &osvault::clear, "name"_a, R"doc(Remove all entries from the named vault

Use the same storage scope, interaction policy and serialization requirements as vault
An absent vault needs no cleanup
A failure may leave some entries already removed
Retry with the same name
Raise ValueError for an invalid name or OSError if the operation fails
)doc");
}
