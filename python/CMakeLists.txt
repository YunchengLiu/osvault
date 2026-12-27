cmake_minimum_required(VERSION 3.28)
project(osvault-python LANGUAGES CXX)

add_subdirectory(.. core EXCLUDE_FROM_ALL)

find_package(Python 3.12 REQUIRED COMPONENTS Interpreter Development.Module Development.SABIModule)
find_package(nanobind 3.0 CONFIG REQUIRED)

# NB_DOMAIN keeps our exception translator out of nanobind's default domain.
nanobind_add_module(_osvault STABLE_ABI NB_SUPPRESS_WARNINGS NB_DOMAIN osvault bindings.cpp)
target_link_libraries(_osvault PRIVATE osvault::osvault)
osvault_setup_target(_osvault)

# cmake-format: off
nanobind_add_stub(osvault-stubs
    MODULE _osvault
    OUTPUT _osvault.pyi
    MARKER_FILE py.typed
    DEPENDS _osvault
)
# cmake-format: on

install(TARGETS _osvault LIBRARY DESTINATION osvault)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/_osvault.pyi" "${CMAKE_CURRENT_BINARY_DIR}/py.typed" DESTINATION osvault)
