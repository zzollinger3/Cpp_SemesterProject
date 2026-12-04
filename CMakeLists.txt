cmake_minimum_required(VERSION 3.20)
project(package_scanner LANGUAGES CXX)

add_subdirectory(extern/pybind11)

pybind11_add_module(package_scanner
	src/bindings.cpp
	src/package_scanner.cpp
	src/native_analyzer.cpp
	src/batch_analyzer.cpp
	src/metadata_parser.cpp
	src/entry_points_parser.cpp
)
target_compile_features(package_scanner PRIVATE cxx_std_20)

# Put the compiled module in build/python on every platform.
set_target_properties(package_scanner PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/python>"
    RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/python>"
)

# Enable automated testing
enable_testing()

# Metadata parser test executable
add_executable(metadata_parser_tests
    tests/metadata_parser_test.cpp
    src/metadata_parser.cpp
    src/entry_points_parser.cpp
)

target_include_directories(metadata_parser_tests PRIVATE src)
target_compile_features(metadata_parser_tests PRIVATE cxx_std_20)

# Register individual tests
add_test(
    NAME T1_MetadataExtraction
    COMMAND metadata_parser_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures" T1
)

add_test(
    NAME T2_DependencyExtraction
    COMMAND metadata_parser_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures" T2
)

add_test(
    NAME T3_EntryPointExtraction
    COMMAND metadata_parser_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures" T3
)
