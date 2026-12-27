#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include <zlib.h>

namespace zipatch {
namespace detail {
[[noreturn]] inline void fail(const char* msg) { throw std::runtime_error(msg); }

inline std::uint32_t u32le(const unsigned char* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

struct InflateGuard {
  z_stream* zs;
  ~InflateGuard() { inflateEnd(zs); }
};
}  // namespace detail

inline std::vector<unsigned char> decodeBlocks(std::span<const unsigned char> blocks,
                                               std::size_t expected) {
  constexpr std::size_t kLimit = 16u << 20;
  if (expected > kLimit) detail::fail("zipatch: expected size too large");
  if (blocks.size() % 128 != 0) detail::fail("zipatch: stream not block aligned");

  std::vector<unsigned char> out;
  out.reserve(expected);

  for (std::size_t off = 0; off < blocks.size();) {
    const unsigned char* base = blocks.data() + off;
    if (detail::u32le(base) != 16) detail::fail("zipatch: bad block header size");
    const std::uint32_t compressed = detail::u32le(base + 8);
    const std::uint32_t decompressed = detail::u32le(base + 12);
    if (decompressed > expected - out.size()) detail::fail("zipatch: output exceeds expected size");

    const bool stored = compressed == 32000;
    const std::size_t payload = stored ? decompressed : compressed;
    if (payload > blocks.size() - off - 16) detail::fail("zipatch: payload out of bounds");
    const std::size_t used = 16 + payload;
    const std::size_t padded = used + ((128 - used % 128) % 128);
    if (padded > blocks.size() - off) detail::fail("zipatch: padding out of bounds");

    if (stored) {
      out.insert(out.end(), base + 16, base + 16 + payload);
    } else {
      std::vector<unsigned char> tmp(static_cast<std::size_t>(decompressed) + 1);
      z_stream zs{};
      if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) detail::fail("zipatch: inflate init failed");
      detail::InflateGuard guard{&zs};
      zs.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(base + 16));
      zs.avail_in = static_cast<uInt>(compressed);
      zs.next_out = tmp.data();
      zs.avail_out = static_cast<uInt>(tmp.size());
      int ret = Z_OK;
      while (ret == Z_OK) {
        const uInt in0 = zs.avail_in;
        const uInt out0 = zs.avail_out;
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret == Z_OK && zs.avail_in == in0 && zs.avail_out == out0)
          detail::fail("zipatch: inflate stalled");
      }
      if (ret != Z_STREAM_END || zs.avail_in != 0 || zs.total_in != compressed ||
          zs.total_out != decompressed)
        detail::fail("zipatch: corrupt deflate stream");
      out.insert(out.end(), tmp.begin(), tmp.begin() + decompressed);
    }
    off += padded;
  }
  if (out.size() != expected) detail::fail("zipatch: unexpected decompressed size");
  return out;
}
}  // namespace zipatch
