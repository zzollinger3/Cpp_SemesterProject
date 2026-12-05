#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

#include "package_analyzer.h"
#include "package_scanner.h"

namespace fs = std::filesystem;

namespace {

// An empty directory, named after the running test and removed afterwards.
class TempDir {
public:
    explicit TempDir(const std::string& suffix = "") {
        const auto* info =
            ::testing::UnitTest::GetInstance()->current_test_info();
        path_ = fs::temp_directory_path() /
                (std::string("scanner_") + info->name() + suffix);
        fs::remove_all(path_);
        fs::create_directories(path_);
    }

    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const fs::path& path() const { return path_; }
    std::string str() const { return path_.string(); }

private:
    fs::path path_;
};

// Creates a file of exactly `size` bytes, including parent folders.
void write_file(const fs::path& root, const std::string& relative,
                std::size_t size) {
    const fs::path full = root / relative;
    fs::create_directories(full.parent_path());
    std::ofstream out(full, std::ios::binary);
    out << std::string(size, 'x');
}

const FileInfo* find_file(const ScanResult& result, const std::string& path) {
    for (const FileInfo& file : result.files) {
        if (file.path == path) {
            return &file;
        }
    }
    return nullptr;
}

// Records how the scanner calls it.
class FakeAnalyzer : public PackageAnalyzer {
public:
    int calls = 0;
    std::size_t files_seen = 0;
    std::string root_seen;

    void analyze(const std::string& root,
                 const std::vector<FileInfo>& files,
                 ScanResult& result) override {
        ++calls;
        files_seen = files.size();
        root_seen = root;
        result.metadata.name = "fake";
    }
};

}  // namespace

// T8: every file is listed once, with a relative path, size and category.
TEST(T8, InventoryAndClassification) {
    TempDir dir;
    write_file(dir.path(), "pkg/__init__.py", 100);
    write_file(dir.path(), "pkg/_core.so", 1000);
    write_file(dir.path(), "pkg/data.json", 50);
    write_file(dir.path(), "pkg-1.0.dist-info/METADATA", 10);
    write_file(dir.path(), "pkg-1.0.dist-info/hook.py", 30);

    PackageScanner scanner;
    ScanResult result = scanner.scan(dir.str());

    ASSERT_EQ(result.files.size(), 5u);
    EXPECT_EQ(result.total_bytes, 1190u);

    struct Expected {
        const char* path;
        FileType type;
        std::uint64_t size;
    };
    const Expected expected[] = {
        {"pkg/__init__.py", FileType::Python, 100},
        {"pkg/_core.so", FileType::NativeLibrary, 1000},
        {"pkg/data.json", FileType::DataOther, 50},
        {"pkg-1.0.dist-info/METADATA", FileType::Metadata, 10},
        // The .dist-info rule wins over the .py extension.
        {"pkg-1.0.dist-info/hook.py", FileType::Metadata, 30},
    };

    for (const Expected& e : expected) {
        const FileInfo* file = find_file(result, e.path);
        ASSERT_NE(file, nullptr) << "missing: " << e.path;
        EXPECT_EQ(file->type, e.type) << e.path;
        EXPECT_EQ(file->size, e.size) << e.path;
    }
}

// T9b: one scanner, reused; nothing carries over from the first package.
TEST(T9b, ScannerReuse) {
    TempDir native_dir("_native");
    write_file(native_dir.path(), "pkg/a.so", 500);
    write_file(native_dir.path(), "pkg/b.pyd", 300);
    write_file(native_dir.path(), "pkg/main.py", 100);

    TempDir pure_dir("_pure");
    write_file(pure_dir.path(), "pkg/main.py", 100);

    PackageScanner scanner;

    ScanResult first = scanner.scan(native_dir.str());
    EXPECT_EQ(first.native_count, 2u);
    EXPECT_EQ(first.native_bytes, 800u);

    ScanResult second = scanner.scan(pure_dir.str());
    EXPECT_EQ(second.native_count, 0u);
    EXPECT_EQ(second.native_bytes, 0u);
    EXPECT_EQ(second.files.size(), 1u);
}

// T10a: a folder that does not exist raises an error.
TEST(T10a, MissingDirectoryThrows) {
    TempDir dir;
    const std::string missing = (dir.path() / "does_not_exist").string();

    PackageScanner scanner;
    EXPECT_THROW(scanner.scan(missing), std::runtime_error);
}

// T10b: a package with no .dist-info still scans, with empty metadata.
TEST(T10b, NoDistInfoGivesEmptyMetadata) {
    TempDir dir;
    write_file(dir.path(), "pkg/__init__.py", 20);

    PackageScanner scanner;
    ScanResult result = scanner.scan(dir.str());

    EXPECT_EQ(result.files.size(), 1u);
    EXPECT_TRUE(result.metadata.name.empty());
    EXPECT_TRUE(result.metadata.version.empty());
    EXPECT_TRUE(result.metadata.requires_python.empty());
    EXPECT_TRUE(result.metadata.dependencies.empty());
    EXPECT_TRUE(result.metadata.entry_points.empty());
}

// T11: the scanner runs a registered analyzer with the full inventory.
TEST(T11, ScannerRunsRegisteredAnalyzer) {
    TempDir dir;
    write_file(dir.path(), "pkg/__init__.py", 10);
    write_file(dir.path(), "pkg/data.json", 20);

    PackageScanner scanner;
    auto fake = std::make_unique<FakeAnalyzer>();
    FakeAnalyzer* observer = fake.get();
    scanner.addAnalyzer(std::move(fake));

    ScanResult result = scanner.scan(dir.str());

    EXPECT_EQ(observer->calls, 1);
    EXPECT_EQ(observer->files_seen, 2u);
    EXPECT_EQ(observer->root_seen, dir.str());
    EXPECT_EQ(result.metadata.name, "fake");

    scanner.scan(dir.str());
    EXPECT_EQ(observer->calls, 2);
}
