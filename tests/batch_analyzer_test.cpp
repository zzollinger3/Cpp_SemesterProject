
#include "batch_analyzer.h"
#include <gtest/gtest.h>
#include <vector>

// TEST(TestSuiteName, TestName)
TEST(T5, BatchStatistics) {

    BatchAnalyzer analyzer;

    // First package
    ScanResult package1{};

    package1.metadata.dependencies = { "requests", "numpy" };

    package1.metadata.entry_points.push_back(
        { "console_scripts", "tool1", "module1:main" }
    );

    package1.native_count = 2;
    package1.native_bytes = 500;

    package1.files = {
        {"file1.py", FileType::Python, 100},
        {"file2.so", FileType::NativeLibrary, 200},
        {"file3.so", FileType::NativeLibrary, 300},
        {"metadata.txt", FileType::Metadata, 50},
        {"data.json", FileType::DataOther, 75}
    };

    // Second package
    ScanResult package2{};

    package2.metadata.dependencies = { "pandas" };

    package2.native_count = 1;
    package2.native_bytes = 300;

    package2.files = {
        {"file3.py", FileType::Python, 150},
        {"file4.py", FileType::Python, 200},
        {"file5.dll", FileType::NativeLibrary, 300},
        {"metadata.txt", FileType::Metadata, 50}
    };

    std::vector<ScanResult> results = { package1, package2 };

    BatchSummary summary = analyzer.summarize_batch(results);

    // Check aggregated results
    EXPECT_EQ(summary.packages, 2);
    EXPECT_EQ(summary.declared_dependencies, 3);
    EXPECT_EQ(summary.packages_with_entry_points, 1);
    EXPECT_EQ(summary.packages_with_native_files, 2);

    EXPECT_EQ(summary.native_files, 3);
    EXPECT_EQ(summary.native_bytes, 800);

    EXPECT_EQ(summary.python_files, 3);
    EXPECT_EQ(summary.metadata_files, 2);
    EXPECT_EQ(summary.other_files, 1);
}
