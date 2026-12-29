#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string>
#include <cstdio>

namespace starctx {

// Zero-dependency SHA-256 and MD5 for built-in Quick Checksum actions (XP–Win11 & Linux)
class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        h_[0] = 0x6a09e667u; h_[1] = 0xbb67ae85u; h_[2] = 0x3c6ef372u; h_[3] = 0xa54ff53au;
        h_[4] = 0x510e527fu; h_[5] = 0x9b05688cu; h_[6] = 0x1f83d9abu; h_[7] = 0x5be0cd19u;
        total_len_ = 0;
        buf_len_ = 0;
    }

    void update(const uint8_t* data, size_t len) {
        total_len_ += len;
        size_t i = 0;
        if (buf_len_ > 0) {
            while (i < len && buf_len_ < 64) {
                buf_[buf_len_++] = data[i++];
            }
            if (buf_len_ == 64) {
                compress(buf_);
                buf_len_ = 0;
            }
        }
        while (i + 64 <= len) {
            compress(data + i);
            i += 64;
        }
        while (i < len) {
            buf_[buf_len_++] = data[i++];
        }
    }

    std::string final_hex() {
        uint64_t bit_len = total_len_ * 8ull;
        buf_[buf_len_++] = 0x80;
        if (buf_len_ > 56) {
            while (buf_len_ < 64) buf_[buf_len_++] = 0;
            compress(buf_);
            buf_len_ = 0;
        }
        while (buf_len_ < 56) buf_[buf_len_++] = 0;
        for (int i = 7; i >= 0; --i) {
            buf_[buf_len_++] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu);
        }
        compress(buf_);

        char out[65];
        for (int i = 0; i < 8; ++i) {
            std::snprintf(out + i * 8, 9, "%08x", h_[i]);
        }
        out[64] = '\0';
        return std::string(out);
    }

    static std::string hash_bytes(const void* data, size_t len) {
        Sha256 ctx;
        ctx.update(static_cast<const uint8_t*>(data), len);
        return ctx.final_hex();
    }

private:
    static inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

    void compress(const uint8_t block[64]) {
        static constexpr uint32_t K[64] = {
            0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
            0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
            0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
            0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
            0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
            0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
            0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
            0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
        };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (uint32_t(block[i * 4]) << 24) | (uint32_t(block[i * 4 + 1]) << 16) |
                   (uint32_t(block[i * 4 + 2]) << 8) | uint32_t(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    uint32_t h_[8]{};
    uint8_t  buf_[64]{};
    size_t   buf_len_ = 0;
    uint64_t total_len_ = 0;
};

class Md5 {
public:
    Md5() { reset(); }

    void reset() {
        a0_ = 0x67452301u; b0_ = 0xefcdab89u; c0_ = 0x98badcfeu; d0_ = 0x10325476u;
        total_len_ = 0;
        buf_len_ = 0;
    }

    void update(const uint8_t* data, size_t len) {
        total_len_ += len;
        size_t i = 0;
        if (buf_len_ > 0) {
            while (i < len && buf_len_ < 64) buf_[buf_len_++] = data[i++];
            if (buf_len_ == 64) { compress(buf_); buf_len_ = 0; }
        }
        while (i + 64 <= len) { compress(data + i); i += 64; }
        while (i < len) buf_[buf_len_++] = data[i++];
    }

    std::string final_hex() {
        uint64_t bit_len = total_len_ * 8ull;
        buf_[buf_len_++] = 0x80;
        if (buf_len_ > 56) {
            while (buf_len_ < 64) buf_[buf_len_++] = 0;
            compress(buf_);
            buf_len_ = 0;
        }
        while (buf_len_ < 56) buf_[buf_len_++] = 0;
        for (int i = 0; i < 8; ++i) {
            buf_[buf_len_++] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu);
        }
        compress(buf_);

        uint8_t dig[16];
        auto put = [&](int off, uint32_t v) {
            dig[off] = v & 0xFFu; dig[off+1] = (v >> 8) & 0xFFu;
            dig[off+2] = (v >> 16) & 0xFFu; dig[off+3] = (v >> 24) & 0xFFu;
        };
        put(0, a0_); put(4, b0_); put(8, c0_); put(12, d0_);
        char out[33];
        for (int i = 0; i < 16; ++i) std::snprintf(out + i * 2, 3, "%02x", dig[i]);
        out[32] = '\0';
        return std::string(out);
    }

    static std::string hash_bytes(const void* data, size_t len) {
        Md5 ctx;
        ctx.update(static_cast<const uint8_t*>(data), len);
        return ctx.final_hex();
    }

private:
    static inline uint32_t rotl(uint32_t x, uint32_t n) { return (x << n) | (x >> (32 - n)); }

    void compress(const uint8_t block[64]) {
        static constexpr uint32_t S[64] = {
            7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
            5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
            4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
            6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
        };
        static constexpr uint32_t K[64] = {
            0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
            0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
            0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
            0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
            0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
            0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
            0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
            0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
        };
        uint32_t M[16];
        for (int i = 0; i < 16; ++i) {
            M[i] = uint32_t(block[i*4]) | (uint32_t(block[i*4+1]) << 8) |
                   (uint32_t(block[i*4+2]) << 16) | (uint32_t(block[i*4+3]) << 24);
        }
        uint32_t A = a0_, B = b0_, C = c0_, D = d0_;
        for (int i = 0; i < 64; ++i) {
            uint32_t F, g;
            if (i < 16) { F = (B & C) | ((~B) & D); g = i; }
            else if (i < 32) { F = (D & B) | ((~D) & C); g = (5 * i + 1) & 15; }
            else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) & 15; }
            else { F = C ^ (B | (~D)); g = (7 * i) & 15; }
            uint32_t tmp = D;
            D = C;
            C = B;
            B = B + rotl(A + F + K[i] + M[g], S[i]);
            A = tmp;
        }
        a0_ += A; b0_ += B; c0_ += C; d0_ += D;
    }

    uint32_t a0_{}, b0_{}, c0_{}, d0_{};
    uint8_t  buf_[64]{};
    size_t   buf_len_ = 0;
    uint64_t total_len_ = 0;
};

} // namespace starctx
