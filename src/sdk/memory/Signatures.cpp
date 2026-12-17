#include <betterf3/memory/Signatures.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstring>
#include <link.h>
#include <string>
#include <utility>
#include <vector>

namespace betterf3::memory {
namespace {

std::array<std::uintptr_t, SignatureCount> addresses{};

// These signatures are the only game functions used by this standalone HUD.
// Keeping them local makes hook installation independent of any other mod.
constexpr std::array<SignatureDefinition, SignatureCount> definitions{{
    SignatureDefinition{SignatureId::VersionString,
        "? ? ? A9 ? ? ? F9 FD 03 00 91 F3 03 08 AA ? ? ? ? E1 03 00 AA ? ? ? ? ? ? ? 91"},
    SignatureDefinition{SignatureId::NormalTick,
        "? ? ? FC ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? 39"},
    SignatureDefinition{SignatureId::Time,
        "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 ? ? ? F9 ? ? ? F8 ? ? ? F9 ? ? ? F9 00 01 3F D6 ? ? ? F9"},
    SignatureDefinition{SignatureId::ClientInstanceUpdate,
        "? ? ? FC ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 59 D0 3B D5 ? ? ? 52 F5 03 02 2A"},
    SignatureDefinition{SignatureId::ClientInstanceGetRegion,
        "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? B4 ? ? ? F9"},
    SignatureDefinition{SignatureId::BlockSourceGetDimensionId,
        "? ? ? F9 ? ? ? F9 ? ? ? F9 20 00 1F D6 ? ? ? F9 C0 03 5F D6 ? ? ? A9 ? ? ? F9 ? ? ? A9 FD 03 00 91"},
    SignatureDefinition{SignatureId::BlockSourceGetBlock,
        "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 56 D0 3B D5 ? ? ? F9 ? ? ? F9 ? ? ? B9 ? ? ? 79 1F 01 09 6B ? ? ? 54 ? ? ? 79 F3 03 00 AA 1F 01 09 6B ? ? ? 54 E0 03 00 91 F4 03 01 AA ? ? ? ?"},
    SignatureDefinition{SignatureId::BlockSourceGetBrightness,
        "? ? ? A9 ? ? ? F9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? F9 F4 03 01 AA ? ? ? F9 ? ? ? F9 00 01 3F D6 ? ? ? F9 F5 03 00 AA"},
    SignatureDefinition{SignatureId::BlockSourceIsSolidBlockingBlock,
        "? ? ? F9 ? ? ? B9 ? ? ? 29 ? ? ? F9 E1 03 08 2A 80 00 1F D6 ? ? ? D1 ? ? ? A9"},
    SignatureDefinition{SignatureId::HitResultGetEntity,
        "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? 91 53 D0 3B D5 E8 03 00 AA ? ? ? 91 ? ? ? F9 ? ? ? 91 ? ? ? F8 ? ? ? ? ? ? ? 91 ? ? ? ? ? ? ? 36 ? ? ? 91 ? ? ? 52 ? ? ? ? ? ? ? ? E0 03 1F AA ? ? ? F9 ? ? ? F8 1F 01 09 EB ? ? ? 54 ? ? ? A9 ? ? ? F9 ? ? ? 91 C0 03 5F D6 ? ? ? ? ? ? ? 91 C0 03 5F D6 ? ? ? D1 ? ? ? A9"},
    SignatureDefinition{SignatureId::ActorFetchNearbyActorsSorted,
        "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 5B D0 3B D5 F3 03 08 AA F5 03 02 2A ? ? ? F9"},
    SignatureDefinition{SignatureId::MinecraftUIRenderContextDrawText,
        "? ? ? D1 ? ? ? A9 ? ? ? A9 ? ? ? 91 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? A9 ? ? ? BC"},
    SignatureDefinition{SignatureId::MinecraftUIRenderContextFinish,
        "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? F9 ? ? ? 1E"},
}};

constexpr std::size_t instructionSize = sizeof(std::uint32_t);
constexpr std::size_t bucketCount = 1u << 16;

struct FixedByte {
    std::size_t offset;
    std::uint8_t value;
};

struct Pattern {
    const SignatureDefinition* definition{};
    std::size_t size{};
    std::size_t anchorOffset{};
    std::uint32_t anchor{};
    std::vector<FixedByte> fixedBytes;
};

std::uint16_t bucket(std::uint32_t word) {
    return static_cast<std::uint16_t>(word ^ (word >> 16));
}

Pattern compile(const SignatureDefinition& definition) {
    Pattern result{&definition};
    std::uint32_t word = 0;
    unsigned fixedCount = 0;
    auto pattern = definition.pattern;
    while (!pattern.empty()) {
        const auto end = pattern.find(' ');
        const auto token = pattern.substr(0, end);
        if (token != "?") {
            unsigned value = 0;
            const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() || value > 0xff) {
                return {};
            }
            result.fixedBytes.push_back({result.size, static_cast<std::uint8_t>(value)});
            word |= value << (8 * (result.size % instructionSize));
            ++fixedCount;
        }
        ++result.size;
        if (result.size % instructionSize == 0) {
            if (fixedCount == instructionSize && result.anchor == 0) {
                result.anchor = word;
                result.anchorOffset = result.size - instructionSize;
            }
            word = 0;
            fixedCount = 0;
        }
        if (end == std::string_view::npos) break;
        pattern.remove_prefix(end + 1);
    }
    if (result.size == 0 || result.size % instructionSize != 0) return {};
    return result;
}

struct Scan {
    explicit Scan(std::string_view name) : library(name), buckets(bucketCount) {
        for (const auto& definition : definitions) {
            auto pattern = compile(definition);
            if (pattern.anchor != 0) buckets[bucket(pattern.anchor)].push_back(std::move(pattern));
        }
    }

    void segment(std::uintptr_t start, std::size_t size) {
        if (!start || size < instructionSize) return;
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(start);
        const auto alignment = (instructionSize - start % instructionSize) % instructionSize;
        for (std::size_t offset = alignment; offset + instructionSize <= size; offset += instructionSize) {
            std::uint32_t word{};
            std::memcpy(&word, bytes + offset, instructionSize);
            for (const auto& pattern : buckets[bucket(word)]) {
                const auto id = static_cast<std::size_t>(pattern.definition->id);
                if (duplicates[id] || word != pattern.anchor || offset < pattern.anchorOffset) continue;
                const auto first = offset - pattern.anchorOffset;
                if (pattern.size > size - first) continue;
                const auto target = static_cast<std::ptrdiff_t>(first) + pattern.definition->adjustment;
                if (target < 0 || static_cast<std::size_t>(target) + instructionSize > size ||
                    (start + static_cast<std::size_t>(target)) % instructionSize != 0) continue;
                const bool matches = std::all_of(pattern.fixedBytes.begin(), pattern.fixedBytes.end(),
                    [&](const FixedByte& byte) { return bytes[first + byte.offset] == byte.value; });
                if (!matches) continue;
                if (found[id]) {
                    duplicates[id] = true;
                    found[id] = 0;
                    continue;
                }
                found[id] = start + static_cast<std::size_t>(target);
            }
        }
    }

    static int module(dl_phdr_info* info, std::size_t, void* data) {
        auto& scan = *static_cast<Scan*>(data);
        const std::string_view path = info->dlpi_name ? info->dlpi_name : "";
        const auto separator = path.find_last_of('/');
        const auto filename = path.substr(separator == std::string_view::npos ? 0 : separator + 1);
        if (path != scan.library && filename != scan.library) return 0;
        for (ElfW(Half) index = 0; index < info->dlpi_phnum; ++index) {
            const auto& header = info->dlpi_phdr[index];
            if (header.p_type != PT_LOAD || (header.p_flags & (PF_X | PF_R)) != (PF_X | PF_R)) continue;
            scan.segment(info->dlpi_addr + header.p_vaddr, header.p_filesz);
        }
        return 1;
    }

    std::string_view library;
    std::vector<std::vector<Pattern>> buckets;
    std::array<std::uintptr_t, SignatureCount> found{};
    std::array<bool, SignatureCount> duplicates{};
};

} // namespace

bool resolveAll(std::string_view libraryName) {
    Scan scan(libraryName);
    dl_iterate_phdr(Scan::module, &scan);
    addresses = scan.found;
    return std::any_of(addresses.begin(), addresses.end(), [](std::uintptr_t address) { return address != 0; });
}

std::uintptr_t resolve(SignatureId id) {
    const auto index = static_cast<std::size_t>(id);
    return index < addresses.size() ? addresses[index] : 0;
}

void clear() {
    addresses.fill(0);
}

} // namespace betterf3::memory
