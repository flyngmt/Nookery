#include "mods_archive.hpp"

#include <zlib.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace acgc::mods {
namespace {

// Guards against zip bombs: a mod is small, so a large expansion means something is wrong.
constexpr std::size_t kMaxEntryBytes = 16u * 1024u * 1024u;
constexpr std::size_t kMaxTotalBytes = 64u * 1024u * 1024u;

constexpr std::uint32_t kEndOfCentralDirSig = 0x06054b50;
constexpr std::uint32_t kCentralDirSig = 0x02014b50;
constexpr std::uint32_t kLocalHeaderSig = 0x04034b50;
constexpr std::size_t kEndOfCentralDirSize = 22;
constexpr std::size_t kCentralDirFixedSize = 46;
constexpr std::size_t kLocalHeaderFixedSize = 30;

constexpr std::uint16_t kMethodStored = 0;
constexpr std::uint16_t kMethodDeflate = 8;

std::uint16_t u16(const std::string& data, std::size_t at) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(data.data());
    return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8));
}

std::uint32_t u32(const std::string& data, std::size_t at) {
    return static_cast<std::uint32_t>(u16(data, at)) | (static_cast<std::uint32_t>(u16(data, at + 2)) << 16);
}

bool in_bounds(const std::string& data, std::size_t at, std::size_t size) {
    return at <= data.size() && size <= data.size() - at;
}

// Finds the end-of-central-directory record by scanning back from the end, past any comment.
std::size_t find_end_of_central_dir(const std::string& data) {
    if (data.size() < kEndOfCentralDirSize) {
        return std::string::npos;
    }
    const std::size_t lowest = data.size() > 65535 + kEndOfCentralDirSize ? data.size() - 65535 - kEndOfCentralDirSize : 0;
    for (std::size_t at = data.size() - kEndOfCentralDirSize + 1; at-- > lowest;) {
        if (u32(data, at) == kEndOfCentralDirSig) {
            return at;
        }
    }
    return std::string::npos;
}

// Decompresses a raw deflate stream whose expected size is known from the central directory.
std::optional<std::string> inflate_entry(const char* input, std::size_t inputSize, std::size_t expectedSize) {
    std::string output(expectedSize, '\0');
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        return std::nullopt;
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input));
    stream.avail_in = static_cast<uInt>(inputSize);
    stream.next_out = reinterpret_cast<Bytef*>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());
    const int status = inflate(&stream, Z_FINISH);
    const bool complete = status == Z_STREAM_END && stream.total_out == expectedSize;
    inflateEnd(&stream);
    if (!complete) {
        return std::nullopt;
    }
    return output;
}

} // namespace

std::optional<Archive> Archive::open(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        return std::nullopt;
    }
    const std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());

    const std::size_t eocd = find_end_of_central_dir(data);
    if (eocd == std::string::npos) {
        return std::nullopt;
    }
    const std::uint16_t count = u16(data, eocd + 10);
    const std::uint32_t centralSize = u32(data, eocd + 12);
    const std::uint32_t centralOffset = u32(data, eocd + 16);
    if (count == 0xFFFF || centralOffset == 0xFFFFFFFF || centralSize == 0xFFFFFFFF) {
        return std::nullopt; // zip64 is not supported
    }

    Archive archive;
    std::size_t total = 0;
    std::size_t at = centralOffset;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (!in_bounds(data, at, kCentralDirFixedSize) || u32(data, at) != kCentralDirSig) {
            return std::nullopt;
        }
        const std::uint16_t method = u16(data, at + 10);
        const std::uint32_t compressedSize = u32(data, at + 20);
        const std::uint32_t uncompressedSize = u32(data, at + 24);
        const std::uint16_t nameSize = u16(data, at + 28);
        const std::uint16_t extraSize = u16(data, at + 30);
        const std::uint16_t commentSize = u16(data, at + 32);
        const std::uint32_t localOffset = u32(data, at + 42);
        const std::size_t recordSize = kCentralDirFixedSize + nameSize + extraSize + commentSize;
        if (!in_bounds(data, at, recordSize)) {
            return std::nullopt;
        }
        std::string name = data.substr(at + kCentralDirFixedSize, nameSize);
        at += recordSize;

        if (!name.empty() && name.back() == '/') {
            continue; // directory entry
        }
        if (name.find("..") != std::string::npos || (!name.empty() && name.front() == '/')) {
            return std::nullopt; // path traversal: reject the whole package
        }
        if (uncompressedSize > kMaxEntryBytes || total + uncompressedSize > kMaxTotalBytes) {
            return std::nullopt;
        }
        total += uncompressedSize;

        // The local header repeats the name and has its own extra field length.
        if (!in_bounds(data, localOffset, kLocalHeaderFixedSize) || u32(data, localOffset) != kLocalHeaderSig) {
            return std::nullopt;
        }
        const std::size_t dataStart = localOffset + kLocalHeaderFixedSize + u16(data, localOffset + 26) +
                                      u16(data, localOffset + 28);
        if (!in_bounds(data, dataStart, compressedSize)) {
            return std::nullopt;
        }
        const char* payload = data.data() + dataStart;

        std::string contents;
        if (method == kMethodStored) {
            if (compressedSize != uncompressedSize) {
                return std::nullopt;
            }
            contents.assign(payload, compressedSize);
        } else if (method == kMethodDeflate) {
            auto inflated = inflate_entry(payload, compressedSize, uncompressedSize);
            if (!inflated) {
                return std::nullopt;
            }
            contents = std::move(*inflated);
        } else {
            return std::nullopt; // unsupported compression method
        }
        archive.mEntries.emplace(std::move(name), std::move(contents));
    }
    return archive;
}

std::optional<std::string> Archive::read(const std::string& name) const {
    const auto found = mEntries.find(name);
    if (found == mEntries.end()) {
        return std::nullopt;
    }
    return found->second;
}

bool Archive::contains(const std::string& name) const {
    return mEntries.find(name) != mEntries.end();
}

} // namespace acgc::mods
