#include "metadata_parser.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Report a failure if a test condition is not met
void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Expected fixture directory and test name\n";
        return 1;
    }

    std::string root = argv[1];
    std::string test = argv[2];

    std::vector<FileInfo> files = {
        {
            "sample-1.0.dist-info/METADATA",
            FileType::Metadata,
            0
        },
        {
            "sample-1.0.dist-info/entry_points.txt",
            FileType::Metadata,
            0
        }
    };

    MetadataParser parser;

    try {
        PackageMetadata meta = parser.parse(root, files);

        // T1 - Metadata extraction
        if (test == "T1") {
            check(meta.name == "sample", "Incorrect package name");
            check(meta.version == "1.0", "Incorrect version");
            check(meta.requires_python == ">=3.9",
                  "Incorrect Python requirement");
        }

        // T2 - Dependency extraction
        else if (test == "T2") {
            check(meta.dependencies.size() == 3,
                  "Incorrect dependency count");

            check(meta.dependencies[0] == "requests>=2.28",
                  "Incorrect first dependency");

            check(meta.dependencies[1] == "numpy>=1.24",
                  "Incorrect second dependency");

            check(meta.dependencies[2] == "pandas",
                  "Incorrect third dependency");
        }

        // T3 - Entry point extraction
        else if (test == "T3") {
            check(meta.entry_points.size() == 3,
                  "Incorrect entry point count");

            check(meta.entry_points[0].group == "console_scripts",
                  "Incorrect first group");
            check(meta.entry_points[0].name == "sample",
                  "Incorrect first name");
            check(meta.entry_points[0].target == "sample.cli:main",
                  "Incorrect first target");

            check(meta.entry_points[1].group == "console_scripts",
                  "Incorrect second group");
            check(meta.entry_points[1].name == "sample-admin",
                  "Incorrect second name");
            check(meta.entry_points[1].target == "sample.admin:main",
                  "Incorrect second target");

            check(meta.entry_points[2].group == "plugins",
                  "Incorrect plugin group");
            check(meta.entry_points[2].name == "example",
                  "Incorrect plugin name");
            check(meta.entry_points[2].target ==
                  "sample.plugins:Example",
                  "Incorrect plugin target");
        }

        else {
            throw std::runtime_error("Unknown test name");
        }

        std::cout << test << " PASSED\n";
        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << test << " FAILED: " << e.what() << '\n';
        return 1;
    }
}