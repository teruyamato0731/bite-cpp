#include <array>
#include <bite/bite.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "benchmark_schemas.hpp"

#if STUDY_CASE == 0
extern "C" auto probe(std::span<std::byte> out, std::span<const std::byte> src) noexcept {
  bite::writer w{out};
  return w.write(src);
}
#elif STUDY_CASE == 1
extern "C" auto probe(std::span<std::byte> out,
           std::span<const std::byte, 4> src) noexcept {
  bite::writer w{out};
  return w.write(src);
}
#else
#if STUDY_CASE == 2
using T = std::uint32_t;
#elif STUDY_CASE == 3
using T = double;
#elif STUDY_CASE == 4
using T = std::array<std::uint32_t, 4>;
#elif STUDY_CASE == 5
using T = std::array<std::uint32_t, 256>;
#elif STUDY_CASE == 6
using T = std::span<std::uint32_t, 256>;
#elif STUDY_CASE == 7
using T = std::span<std::uint32_t>;
#elif STUDY_CASE == 8
using T = std::span<char>;
#elif STUDY_CASE == 9
using T = std::string_view;
#elif STUDY_CASE == 10
using T = bite_bench::BulkMatrix;
#elif STUDY_CASE == 11
using T = bite_bench::ElementMatrix;
#elif STUDY_CASE == 12
using T = std::span<double>;
#elif STUDY_CASE == 13
using T = bite_bench::SensorPacket;
#endif
#ifdef STUDY_DECODE
extern "C" auto probe(std::span<const std::byte> input, T& dest) noexcept
    -> std::expected<void, bite::error> {
  return bite::decode_into(input, dest);
}
#else
extern "C" auto probe(const T& source, std::span<std::byte> out) noexcept {
  return bite::encode(source, out);
}
#endif
#endif
