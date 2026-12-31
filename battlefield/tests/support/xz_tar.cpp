#include "support/xz_tar.hpp"

#include <lzma.h>

#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace lisan_al_gaib::test_support {

namespace {

struct LzmaStreamGuard {
    lzma_stream strm = LZMA_STREAM_INIT;
    ~LzmaStreamGuard() { lzma_end(&strm); }
};

bool is_all_zero_block(const std::byte* block) {
    for (std::size_t i = 0; i < 512; ++i) {
        if (block[i] != std::byte{0}) {
            return false;
        }
    }
    return true;
}

std::string read_cstr(const std::byte* ptr, std::size_t max_len) {
    std::size_t len = 0;
    while (len < max_len && ptr[len] != std::byte{0}) {
        ++len;
    }
    return std::string(reinterpret_cast<const char*>(ptr), len);
}

std::uint64_t parse_octal(const std::byte* ptr, std::size_t max_len) {
    std::size_t i = 0;
    while (i < max_len && (ptr[i] == std::byte{' '} || ptr[i] == std::byte{'\0'})) {
        ++i;
    }
    std::uint64_t val = 0;
    while (i < max_len) {
        const char ch = static_cast<char>(ptr[i]);
        if (ch == '\0' || ch == ' ') {
            break;
        }
        if (ch < '0' || ch > '7') {
            throw std::runtime_error("Invalid octal digit in ustar tar header");
        }
        val = (val << 3) | static_cast<std::uint64_t>(ch - '0');
        ++i;
    }
    return val;
}

} // namespace

std::vector<std::byte> decompress_xz_bytes(std::span<const std::byte> compressed) {
    LzmaStreamGuard guard;
    const lzma_ret init_ret = lzma_stream_decoder(&guard.strm, UINT64_MAX, LZMA_CONCATENATED);
    if (init_ret != LZMA_OK) {
        throw std::runtime_error("lzma_stream_decoder failed: code=" + std::to_string(init_ret));
    }

    guard.strm.next_in = reinterpret_cast<const std::uint8_t*>(compressed.data());
    guard.strm.avail_in = compressed.size();

    std::vector<std::byte> out;
    std::array<std::uint8_t, 262144> chunk{};

    while (true) {
        guard.strm.next_out = chunk.data();
        guard.strm.avail_out = chunk.size();
        const lzma_ret ret = lzma_code(&guard.strm, LZMA_FINISH);
        const std::size_t produced = chunk.size() - guard.strm.avail_out;
        if (produced > 0) {
            const auto* p = reinterpret_cast<const std::byte*>(chunk.data());
            out.insert(out.end(), p, p + produced);
        }
        if (ret == LZMA_STREAM_END) {
            break;
        }
        if (ret != LZMA_OK) {
            throw std::runtime_error("lzma_code decompression error: code=" + std::to_string(ret));
        }
    }
    return out;
}

std::vector<std::byte> decompress_xz_file(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::in);
    if (!ifs) {
        throw std::runtime_error("Failed to open .xz file read-only: " + path.string());
    }
    ifs.seekg(0, std::ios::end);
    const auto sz = static_cast<std::size_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    std::vector<std::byte> raw(sz);
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(sz))) {
        throw std::runtime_error("Failed to read .xz file: " + path.string());
    }
    return decompress_xz_bytes(raw);
}

std::map<std::string, std::vector<std::byte>> extract_tar_bytes(std::span<const std::byte> tar_data) {
    if (tar_data.size() % 512 != 0) {
        throw std::runtime_error("Tar archive size is not a multiple of 512 bytes");
    }
    std::map<std::string, std::vector<std::byte>> files;
    std::size_t pos = 0;

    while (pos + 512 <= tar_data.size()) {
        const std::byte* hdr = tar_data.data() + pos;
        pos += 512;
        if (is_all_zero_block(hdr)) {
            break;
        }

        const std::string name = read_cstr(hdr + 0, 100);
        const std::uint64_t size = parse_octal(hdr + 124, 12);
        const char typeflag = static_cast<char>(hdr[156]);
        const std::string prefix = read_cstr(hdr + 345, 155);
        const std::string full_name = prefix.empty() ? name : (prefix + "/" + name);

        const std::size_t padded_size = static_cast<std::size_t>(((size + 511ULL) / 512ULL) * 512ULL);
        if (pos + padded_size > tar_data.size()) {
            throw std::runtime_error("Truncated tar entry payload: " + full_name);
        }

        if (typeflag == '0' || typeflag == '\0') {
            std::vector<std::byte> content(static_cast<std::size_t>(size));
            if (size > 0) {
                std::memcpy(content.data(), tar_data.data() + pos, static_cast<std::size_t>(size));
            }
            files.emplace(full_name, std::move(content));
        }
        pos += padded_size;
    }

    return files;
}

std::map<std::string, std::vector<std::byte>> extract_tar_xz_file(const std::filesystem::path& path) {
    const auto tar_bytes = decompress_xz_file(path);
    return extract_tar_bytes(tar_bytes);
}

} // namespace lisan_al_gaib::test_support
