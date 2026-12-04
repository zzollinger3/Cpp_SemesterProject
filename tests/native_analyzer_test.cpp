
#include "native_analyzer.h"
#include <gtest/gtest.h>
#include <vector>

// Test 1: Correctly counts native files and their total size
TEST(T4, NativeStatistics) {

    NativeAnalyzer analyzer;

    std::vector<FileInfo> files = {
        {"module.py", FileType::Python, 100},
        {"library.so", FileType::NativeLibrary, 500},
        {"metadata.txt", FileType::Metadata, 200},
        {"extension.pyd", FileType::NativeLibrary, 300},
        {"data.json", FileType::DataOther, 400}
    };

    analyzer.analyze(files);

    EXPECT_EQ(analyzer.get_native_count(), 2);
    EXPECT_EQ(analyzer.get_native_bytes(), 800);
}


TEST(T9a, NativeAnalyzerReuse) {
    NativeAnalyzer analyzer;

    // First package: contains 2 native files
    std::vector<FileInfo> first_package = {
        {"library.so", FileType::NativeLibrary, 500},
        {"extension.pyd", FileType::NativeLibrary, 300},
        {"main.py", FileType::Python, 100}
    };

    analyzer.analyze(first_package);

    EXPECT_EQ(analyzer.get_native_count(), 2);
    EXPECT_EQ(analyzer.get_native_bytes(), 800);

    // Second package: contains no native files
    std::vector<FileInfo> second_package = {
        {"main.py", FileType::Python, 100},
        {"helper.py", FileType::Python, 200}
    };

    analyzer.analyze(second_package);

    // Statistics should reset instead of carrying over
    EXPECT_EQ(analyzer.get_native_count(), 0);
    EXPECT_EQ(analyzer.get_native_bytes(), 0);
}