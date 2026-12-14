"""Generate independent experimental include trees; never edit include/."""
from pathlib import Path
import shutil
import sys

MODES = ("base", "offset", "copy", "ranges", "memcpy", "bulk-encode",
         "bulk-decode", "bulk-both", "combined")


def replace(text, old, new):
    if text.count(old) != 1:
        raise RuntimeError("prototype anchor changed: " + old)
    return text.replace(old, new)


def generate(root):
    for mode in MODES:
        dest = root / mode / "include"
        shutil.copytree("include", dest, dirs_exist_ok=True)
        writer = dest / "bite/writer.hpp"
        codec = dest / "bite/codec.hpp"
        w = writer.read_text()
        c = codec.read_text()
        loop = """    for (const auto byte : bytes) {
      output_[offset_++] = byte;
    }"""
        if mode == "offset":
            w = replace(w, loop, """    auto pos = offset_;
    for (const auto byte : bytes) {
      output_[pos++] = byte;
    }
    offset_ = pos;""")
        if mode in ("copy", "ranges"):
            w = w.replace("#include <bite/error.hpp>", "#include <algorithm>\n#include <bite/error.hpp>")
            operation = ("std::copy(bytes.begin(), bytes.end(), output_.data() + offset_);"
                         if mode == "copy" else
                         "std::ranges::copy(bytes, output_.data() + offset_);")
            w = replace(w, loop, f"""    if (!bytes.empty()) {{
      {operation}
      offset_ += bytes.size();
    }}""")
        if mode in ("memcpy", "combined"):
            w = w.replace("#include <cstddef>", "#include <cstddef>\n#include <cstring>")
            w = replace(w, loop, """    if consteval {
      for (const auto byte : bytes) {
        output_[offset_++] = byte;
      }
    } else {
      if (!bytes.empty()) {
        std::memcpy(output_.data() + offset_, bytes.data(), bytes.size());
        offset_ += bytes.size();
      }
    }""")
        writer.write_text(w)

        if mode in ("bulk-encode", "bulk-decode", "bulk-both", "combined"):
            c = c.replace("#include <cstdint>", "#include <cstdint>\n#include <cstring>\n#include <iterator>")
            # Restrict to known wire scalars, not arbitrary trivially-copyable objects.
            c = replace(c, "using bounded_writer = bounded_cursor<writer>;", """template <class T>
inline constexpr bool bulk_wire_scalar = [] {
  using E = std::remove_cv_t<T>;
  if constexpr (std::is_volatile_v<T>) {
    return false;
  } else if constexpr (std::same_as<E, std::byte>) {
    return true;
  } else if constexpr (std::same_as<E, char> || std::same_as<E, signed char> ||
                       std::same_as<E, unsigned char> ||
                       std::same_as<E, std::int16_t> || std::same_as<E, std::uint16_t> ||
                       std::same_as<E, std::int32_t> || std::same_as<E, std::uint32_t> ||
                       std::same_as<E, std::int64_t> || std::same_as<E, std::uint64_t>) {
    return std::numeric_limits<E>::digits + std::is_signed_v<E> == sizeof(E) * CHAR_BIT &&
           (sizeof(E) == 1 || std::endian::native == std::endian::little);
  } else if constexpr (std::same_as<E, float> || std::same_as<E, double>) {
    return std::numeric_limits<E>::is_iec559 &&
           sizeof(E) == (std::same_as<E, float> ? 4 : 8) &&
           std::endian::native == std::endian::little;
  } else {
    return false;
  }
}();

using bounded_writer = bounded_cursor<writer>;""")
            if mode in ("bulk-encode", "bulk-both", "combined"):
                c = replace(c, """    std::expected<void, error> result{};
    for (const auto& element : value) {
""", """    using Element = typename sequence_traits<U>::value_type;
    if constexpr (bulk_wire_scalar<Element>) {
      if (!std::is_constant_evaluated()) {
        const auto count = std::size(value);
        if (count == 0) {
          return {};
        }
        if (count <= output.remaining() / sizeof(Element)) {
          return output.write(std::as_bytes(std::span{std::data(value), count}));
        }
      }
    }
    std::expected<void, error> result{};
    for (const auto& element : value) {
""")
            if mode in ("bulk-decode", "bulk-both", "combined"):
                c = replace(c, """    std::expected<void, error> result{};
    for (auto& element : value) {
""", """    using Element = typename sequence_traits<U>::value_type;
    if constexpr (bulk_wire_scalar<Element>) {
      if (!std::is_constant_evaluated()) {
        const auto count = std::size(value);
        if (count == 0) {
          return {};
        }
        // Preserve per-element partial updates and boundary error precedence
        // when the complete payload does not fit the effective cursor.
        if (count <= input.remaining() / sizeof(Element)) {
          const auto bytes = input.read(count * sizeof(Element));
          if (!bytes) {
            return std::unexpected(bytes.error());
          }
          std::memcpy(std::data(value), bytes->data(), bytes->size());
          return {};
        }
      }
    }
    std::expected<void, error> result{};
    for (auto& element : value) {
""")
        codec.write_text(c)


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
