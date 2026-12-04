def result_to_record(result):
    """One results.json record. Every value comes from the C++ ScanResult."""
    meta = result.metadata
    return {
        "name": meta.name,
        "version": meta.version,
        "requires_python": meta.requires_python,
        "dependencies": list(meta.dependencies),
        "entry_points": [
            {"group": ep.group, "name": ep.name, "target": ep.target}
            for ep in meta.entry_points
        ],
        "total_files": len(result.files),
        "total_bytes": result.total_bytes,
        "native_count": result.native_count,
        "native_bytes": result.native_bytes,
    }

def print_inventory_sample(project_name, result):
    print(f"\nInventory sample for {project_name}:")
    print("-" * 78)
    print(f"{'Path':<50} {'Category':<14} {'Size (bytes)':>12}")
    print("-" * 78)

    for file in result.files[:10]:
        print(f"{file.path:<50} {file.type.name:<14} {file.size:>12}")

def print_summary(summary):
    print("\n=== Batch Summary ===")
    print(f"Packages analyzed: {summary.packages}")
    print(f"Declared dependencies: {summary.declared_dependencies}")
    print(f"Packages with entry points: {summary.packages_with_entry_points}")
    print(f"Packages with native files: {summary.packages_with_native_files}")

    print("\n=== File Statistics ===")
    print(f"Python files: {summary.python_files}")
    print(f"Native files: {summary.native_files}")
    print(f"Metadata files: {summary.metadata_files}")
    print(f"Data/Other files: {summary.other_files}")
    print(f"Native bytes: {summary.native_bytes}")
