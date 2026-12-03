#pragma once

#include "package_scanner.h"

class PackageAnalyzer {
public:
    virtual ~PackageAnalyzer() = default;

    virtual void analyze(
        const std::string& root,
        const std::vector<FileInfo>& files,
        ScanResult& result
    ) = 0;
};