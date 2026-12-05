#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

enum class FileType { Python, NativeLibrary, Metadata, DataOther };

struct FileInfo {
    std::string path;
    FileType type{};
    std::uint64_t size{};
};

struct EntryPoint {
    std::string group;
    std::string name;
    std::string target;
};

struct PackageMetadata {
    std::string name;
    std::string version;
    std::string requires_python; // Empty when absent
    std::vector<std::string> dependencies; // Every Requires-Dist value
    std::vector<EntryPoint> entry_points;
};

struct ScanResult {
    std::vector<FileInfo> files;
    std::uint64_t total_bytes{};
    PackageMetadata metadata;
    std::uint64_t native_count{};
    std::uint64_t native_bytes{};
};

struct BatchSummary {
    std::size_t packages{};
    std::size_t declared_dependencies{};
    std::size_t packages_with_entry_points{};
    std::size_t packages_with_native_files{};
    std::uint64_t native_files{};
    std::uint64_t native_bytes{};

    // File category counts
    std::size_t python_files{};
    std::size_t metadata_files{};
    std::size_t other_files{};
};

// package_analyzer.h includes this header, so only a forward declaration
// is possible here.
class PackageAnalyzer;

// Scans one extracted wheel and runs each registered analyzer on its inventory.
class PackageScanner {
private:
    std::vector<std::unique_ptr<PackageAnalyzer>> analyzers;

    std::vector<FileInfo> buildInventory(const std::string& root) const;
    static FileType classify(const std::filesystem::path& relative);

public:
    // Defined in the .cpp, where PackageAnalyzer is a complete type.
    PackageScanner();
    ~PackageScanner();

    void addAnalyzer(std::unique_ptr<PackageAnalyzer> analyzer);
    ScanResult scan(const std::string& root);
};

ScanResult scan_directory(const std::string& dir_path);
