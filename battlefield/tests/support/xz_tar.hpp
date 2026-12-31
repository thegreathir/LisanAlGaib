#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace lisan_al_gaib::test_support {

// Read-only in-memory .xz decompression using liblzma
[[nodiscard]] std::vector<std::byte> decompress_xz_bytes(std::span<const std::byte> compressed);
[[nodiscard]] std::vector<std::byte> decompress_xz_file(const std::filesystem::path& path);

// Pure C++ POSIX ustar tar archive extractor (in-memory)
[[nodiscard]] std::map<std::string, std::vector<std::byte>> extract_tar_bytes(
    std::span<const std::byte> tar_data
);

[[nodiscard]] std::map<std::string, std::vector<std::byte>> extract_tar_xz_file(
    const std::filesystem::path& path
);

} // namespace lisan_al_gaib::test_support
