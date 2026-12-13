#pragma once

namespace bf2oe_lens_thermal {
constexpr int Request = 36;
constexpr unsigned ShaderConstant = 12;
constexpr unsigned PacketMask = 0xff800000u;
constexpr unsigned PacketTag = 0x4c800000u;

struct Style {
    unsigned palette = 2; // Iron bow. Packet indices are white hot, black hot, iron bow.
    unsigned contrastPercent = 100;
    unsigned strengthPercent = 100;
    unsigned detailPercent = 35;
};

constexpr bool valid(Style style) {
    return style.palette <= 2 &&
        style.contrastPercent >= 50 && style.contrastPercent <= 150 &&
        style.strengthPercent >= 50 && style.strengthPercent <= 150 &&
        style.detailPercent <= 100;
}

constexpr unsigned encode(Style style) {
    if (!valid(style)) return 0;
    return PacketTag | style.palette | ((style.contrastPercent - 50) << 2) |
        ((style.strengthPercent - 50) << 9) | (style.detailPercent << 16);
}

constexpr Style decode(unsigned packet) {
    if ((packet & PacketMask) != PacketTag) return {};
    const Style style{packet & 3u, ((packet >> 2) & 127u) + 50u,
        ((packet >> 9) & 127u) + 50u, (packet >> 16) & 127u};
    return valid(style) ? style : Style{};
}
}
