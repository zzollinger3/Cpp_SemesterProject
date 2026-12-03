#pragma once

#include "package_analyzer.h"

class MetadataParser : public PackageAnalyzer {
private:
    std::vector<EntryPoint> parseEntryPoints(
        const std::string& path
    );

public:
    MetadataParser() = default;
    ~MetadataParser() override = default;

    PackageMetadata parse(
        const std::string& root,
        const std::vector<FileInfo>& files
    );

    void analyze(
        const std::string& root,
        const std::vector<FileInfo>& files,
        ScanResult& result
    ) override;
};