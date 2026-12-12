// Minimal raw-DEFLATE decompressor (RFC 1951), puff-style canonical Huffman.
// Used only to unpack .avi entries from a zip in Mods\ (movieproxy.cpp).
// Returns the number of bytes produced, or -1 on any error. The output must
// have room for the expected size; producing more than cap is an error.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace inflate_detail {

struct Bits {
    const uint8_t* p;
    const uint8_t* end;
    unsigned buf = 0;
    int cnt = 0;
    int get(int need) {
        while (cnt < need) {
            if (p >= end) return -1;
            buf |= (unsigned)*p++ << cnt;
            cnt += 8;
        }
        int v = (int)(buf & ((1u << need) - 1));
        buf >>= need;
        cnt -= need;
        return v;
    }
    void align() { buf = 0; cnt = 0; }
};

struct Huff {
    short count[16];
    short symbol[320];
};

// Build canonical Huffman decode tables from code lengths. 0 = ok, <0 = error.
inline int construct(Huff& h, const uint8_t* lengths, int n) {
    memset(h.count, 0, sizeof(h.count));
    for (int i = 0; i < n; i++) h.count[lengths[i]]++;
    if (h.count[0] == n) return 0; // no symbols (e.g. empty distance set)
    int left = 1;
    for (int len = 1; len < 16; len++) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return -1; // over-subscribed
    }
    short offs[16];
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = offs[len] + h.count[len];
    for (int i = 0; i < n; i++)
        if (lengths[i]) h.symbol[offs[lengths[i]]++] = (short)i;
    return left > 0 ? -2 : 0; // incomplete is an error unless handled by caller for dist
}

inline int decode(Bits& b, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        int bit = b.get(1);
        if (bit < 0) return -1;
        code |= bit;
        int count = h.count[len];
        if (code - first < count) return h.symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

static const short kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                   35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const short kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const short kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                    8193, 12289, 16385, 24577};
static const short kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                     7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

inline int compressed(Bits& b, const Huff& lit, const Huff& dist, uint8_t* out, size_t cap, size_t& produced) {
    for (;;) {
        int sym = decode(b, lit);
        if (sym < 0) return -1;
        if (sym == 256) return 0;
        if (sym < 256) {
            if (produced >= cap) return -1;
            out[produced++] = (uint8_t)sym;
            continue;
        }
        sym -= 257;
        if (sym >= 29) return -1;
        int extra = b.get(kLenExtra[sym]);
        if (extra < 0) return -1;
        int len = kLenBase[sym] + extra;
        int dsym = decode(b, dist);
        if (dsym < 0 || dsym >= 30) return -1;
        extra = b.get(kDistExtra[dsym]);
        if (extra < 0) return -1;
        int d = kDistBase[dsym] + extra;
        if ((size_t)d > produced || produced + (size_t)len > cap) return -1;
        const uint8_t* from = out + produced - d;
        for (int i = 0; i < len; i++) out[produced++] = from[i];
    }
}

inline int inflateBlock(Bits& b, uint8_t* out, size_t cap, size_t& produced) {
    Huff lit, dist;
    uint8_t lengths[320];
    int type = b.get(2);
    if (type < 0) return -1;
    if (type == 0) {
        b.align();
        int len = b.get(16), nlen = b.get(16);
        if (len < 0 || nlen < 0 || (len & 0xffff) != (~nlen & 0xffff)) return -1;
        if (produced + (size_t)len > cap) return -1;
        for (int i = 0; i < len; i++) {
            int v = b.get(8);
            if (v < 0) return -1;
            out[produced++] = (uint8_t)v;
        }
        return 0;
    }
    if (type == 1) {
        for (int i = 0; i < 144; i++) lengths[i] = 8;
        for (int i = 144; i < 256; i++) lengths[i] = 9;
        for (int i = 256; i < 280; i++) lengths[i] = 7;
        for (int i = 280; i < 288; i++) lengths[i] = 8;
        if (construct(lit, lengths, 288) != 0) return -1;
        for (int i = 0; i < 30; i++) lengths[i] = 5;
        int dr = construct(dist, lengths, 30); // 30 of 32 codes: incomplete by design
        if (dr != 0 && dr != -2) return -1;
        return compressed(b, lit, dist, out, cap, produced);
    }
    if (type == 2) {
        int hlit = b.get(5), hdist = b.get(5), hclen = b.get(4);
        if (hlit < 0 || hdist < 0 || hclen < 0) return -1;
        hlit += 257; hdist += 1; hclen += 4;
        if (hlit > 288 || hdist > 32) return -1;
        static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        uint8_t clen[19] = {0};
        for (int i = 0; i < hclen; i++) {
            int v = b.get(3);
            if (v < 0) return -1;
            clen[order[i]] = (uint8_t)v;
        }
        Huff chuff;
        if (construct(chuff, clen, 19) != 0) return -1;
        int n = hlit + hdist;
        int idx = 0;
        while (idx < n) {
            int sym = decode(b, chuff);
            if (sym < 0) return -1;
            if (sym < 16) {
                lengths[idx++] = (uint8_t)sym;
            } else if (sym == 16) {
                if (idx == 0) return -1;
                int rep = b.get(2);
                if (rep < 0) return -1;
                rep += 3;
                if (idx + rep > n) return -1;
                uint8_t prev = lengths[idx - 1];
                while (rep--) lengths[idx++] = prev;
            } else if (sym == 17) {
                int rep = b.get(3);
                if (rep < 0) return -1;
                rep += 3;
                if (idx + rep > n) return -1;
                while (rep--) lengths[idx++] = 0;
            } else {
                int rep = b.get(7);
                if (rep < 0) return -1;
                rep += 11;
                if (idx + rep > n) return -1;
                while (rep--) lengths[idx++] = 0;
            }
        }
        if (construct(lit, lengths, hlit) != 0) return -1;
        // A single distance code with length 1 is incomplete by the generic
        // check but valid in DEFLATE; construct() reports it via left>0 as
        // -2 on the lit table only for the generic case. Distance tables in
        // practice are complete or single-code; accept -2 here.
        int dr = construct(dist, lengths + hlit, hdist);
        if (dr != 0 && dr != -2) return -1;
        return compressed(b, lit, dist, out, cap, produced);
    }
    return -1;
}

} // namespace inflate_detail

inline int inflate_raw(const uint8_t* in, size_t inLen, uint8_t* out, size_t outCap) {
    inflate_detail::Bits b;
    b.p = in;
    b.end = in + inLen;
    size_t produced = 0;
    int last;
    do {
        last = b.get(1);
        if (last < 0) return -1;
        if (inflate_detail::inflateBlock(b, out, outCap, produced) != 0) return -1;
    } while (!last);
    return (int)produced;
}
