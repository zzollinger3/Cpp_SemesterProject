#include "metadata_parser.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>

PackageMetadata MetadataParser::parse(
    const std::string& root,
    const std::vector<FileInfo>& files
) {
    PackageMetadata meta;

    // Locate and parse entry points independently of METADATA
    for (const auto& file : files) {
        std::filesystem::path relative_path(file.path);

        if (relative_path.filename() == "entry_points.txt" &&
            relative_path.parent_path().extension() == ".dist-info") {

            auto entries = parseEntryPoints(
                (std::filesystem::path(root) / relative_path).string()
            );

            meta.entry_points.insert(
                meta.entry_points.end(),
                entries.begin(),
                entries.end()
            );
        }
    }

    // Find METADATA file
    std::string metadata_path;

    for (const auto& f : files) {
        std::string fixed = f.path;

        // Make the slashes normal for all systems
        std::replace(fixed.begin(), fixed.end(), '\\', '/');

        if (fixed.find("METADATA") != std::string::npos &&
            fixed.find("dist-info") != std::string::npos) {
            metadata_path = root + "/" + fixed;
            break;
        }
    }

    if (metadata_path.empty()) {
        return meta;
    }

    // Open file
    std::ifstream in(metadata_path);

    if (!in) {
        return meta;
    }

    // Read header section until a blank line
    std::string line;
    std::string current_field;
    std::string current_value;

    auto flush_field = [&](const std::string& field,
                           const std::string& value) {
        if (field == "Name") {
            meta.name = value;
        }
        else if (field == "Version") {
            meta.version = value;
        }
        else if (field == "Requires-Python") {
            meta.requires_python = value;
        }
        else if (field == "Requires-Dist") {
            // There can be multiple dependencies
            meta.dependencies.push_back(value);
        }
    };

    while (std::getline(in, line)) {
        // Quit at the end of the header section
        if (line.empty()) {
            break;
        }

        // Continue parsing if the line begins with whitespace
        if (line[0] == ' ' || line[0] == '\t') {
            current_value += line;
            continue;
        }

        // Store the previous field
        if (!current_field.empty()) {
            flush_field(current_field, current_value);
            current_field.clear();
            current_value.clear();
        }

        // Find the next field
        auto pos = line.find(':');

        if (pos != std::string::npos) {
            current_field = line.substr(0, pos);
            current_value = line.substr(pos + 1);

            // Trim any whitespace
            current_value.erase(
                0,
                current_value.find_first_not_of(" \t")
            );
        }
    }

    // Store the last field
    if (!current_field.empty()) {
        flush_field(current_field, current_value);
    }

    return meta;
}

// Implement the PackageAnalyzer strategy interface
void MetadataParser::analyze(
    const std::string& root,
    const std::vector<FileInfo>& files,
    ScanResult& result
) {
    result.metadata = parse(root, files);
}