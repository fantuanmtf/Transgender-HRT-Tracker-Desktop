#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "hrt/crypto/wipe.h"

namespace hrt {

// Stack-owned fixed-size byte buffer whose destructor wipes its contents.
template <std::size_t N>
class SecretArray {
public:
    SecretArray() = default;
    SecretArray(const SecretArray&) = delete;
    SecretArray& operator=(const SecretArray&) = delete;
    ~SecretArray() { hrt_secure_zero(bytes_.data(), bytes_.size()); }

    std::uint8_t* data() noexcept { return bytes_.data(); }
    const std::uint8_t* data() const noexcept { return bytes_.data(); }
    static constexpr std::size_t size() noexcept { return N; }
    std::uint8_t& operator[](std::size_t index) noexcept { return bytes_[index]; }
    const std::uint8_t& operator[](std::size_t index) const noexcept { return bytes_[index]; }

private:
    std::array<std::uint8_t, N> bytes_{};
};

}  // namespace hrt
