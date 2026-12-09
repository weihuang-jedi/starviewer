# Unit tests (enabled with -DSV_BUILD_TESTS=ON). No test framework: each executable
# returns non-zero on failure. Synthetic data comes from `sv-container.sh testdata`;
# override its location with the SV_TESTDATA environment variable.

set(SV_TESTDATA_DEFAULT "${CMAKE_SOURCE_DIR}/../harness/testdata")

# --- reader tests: NetCDF only, no Qt/GL at run time --------------------------------
add_executable(sv_tests test_readers.cpp)

target_include_directories(sv_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/ncreader
    ${NetCDF_INCLUDE_DIRS}
)

target_compile_definitions(sv_tests PRIVATE
    SV_TESTDATA_DEFAULT="${SV_TESTDATA_DEFAULT}"
)

target_link_libraries(sv_tests PRIVATE
    ncreader
    ${NetCDF_LIBRARIES}
)

add_test(NAME test_readers COMMAND sv_tests)

# --- Lister bounds (R11): compiles lister.cpp directly, links GL for its symbols ----
find_package(Qt5 REQUIRED COMPONENTS Widgets)
find_library(SV_GL_LIBRARY NAMES GL)

add_executable(sv_test_lister
    test_lister.cpp
    ${CMAKE_SOURCE_DIR}/shared/lister.cpp
)

target_include_directories(sv_test_lister PRIVATE
    ${CMAKE_SOURCE_DIR}/shared
)

target_link_libraries(sv_test_lister PRIVATE
    Qt5::Widgets
    ${SV_GL_LIBRARY}
)

add_test(NAME test_lister COMMAND sv_test_lister)
