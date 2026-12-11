#include <bite/bite.hpp>
#include <optional>
#include <span>
#include <cstdint>
#include <cstddef>
using Span = std::span<std::optional<std::uint16_t>>;
#ifdef PROBE_SIZE
[[gnu::noinline]] auto probe_size(Span source) { return bite::encoded_size(source); }
#endif
#ifdef PROBE_ENCODE
[[gnu::noinline]] auto probe_encode(Span source, std::span<std::byte> output) { return bite::encode(source, output); }
#endif
