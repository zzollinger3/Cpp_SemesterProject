#include "package_scanner.h"

#include <filesystem>
#include <utility>

#include "metadata_parser.h"
#include "native_analyzer.h"

namespace fs = std::filesystem;

PackageScanner::PackageScanner() {
    analyzers.push_back(std::make_unique<NativeAnalyzer>());
    analyzers.push_back(std::make_unique<MetadataParser>());
}

PackageScanner::~PackageScanner() = default;

void PackageScanner::addAnalyzer(std::unique_ptr<PackageAnalyzer> analyzer) {
    analyzers.push_back(std::move(analyzer));
}

// Takes a path relative to the wheel root.
FileType PackageScanner::classify(const fs::path& relative) {
    // Checked first, so a .py file inside .dist-info is still Metadata.
    if (relative.generic_string().find(".dist-info/") != std::string::npos) {
        return FileType::Metadata;
    }

    std::string extension = relative.extension().string();

    if (extension == ".py") {
        return FileType::Python;
    }

    if (extension == ".so" ||
        extension == ".pyd" ||
        extension == ".dll" ||
        extension == ".dylib") {
        return FileType::NativeLibrary;
    }

    return FileType::DataOther;
}

std::vector<FileInfo> PackageScanner::buildInventory(
    const std::string& root
) const {
    std::vector<FileInfo> files;
    const fs::path root_path(root);

    for (const auto& entry : fs::recursive_directory_iterator(root_path)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        const fs::path relative = entry.path().lexically_relative(root_path);

        FileInfo file;
        file.path = relative.generic_string();
        file.type = classify(relative);
        file.size = entry.file_size();

        files.push_back(file);
    }

    return files;
}

ScanResult PackageScanner::scan(const std::string& root) {
    ScanResult result;
    result.files = buildInventory(root);

    for (const FileInfo& file : result.files) {
        result.total_bytes += file.size;
    }

    for (auto& analyzer : analyzers) {
        analyzer->analyze(root, result.files, result);
    }

    return result;
}

ScanResult scan_directory(const std::string& dir_path) {
    PackageScanner scanner;
    return scanner.scan(dir_path);
}
