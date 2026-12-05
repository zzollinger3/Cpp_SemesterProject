#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "package_analyzer.h"

class NativeAnalyzer : public PackageAnalyzer {
private:
    std::uint64_t native_count = 0;
    std::uint64_t native_bytes = 0;

public:
    NativeAnalyzer() = default;
    ~NativeAnalyzer() override = default;

    void analyze(const std::vector<FileInfo>& files);

    void analyze(const std::string& root,
                 const std::vector<FileInfo>& files,
                 ScanResult& result) override;

    std::uint64_t get_native_count() const;
    std::uint64_t get_native_bytes() const;
};
