#pragma once

#include <cctype>
#include <cstdint>

namespace mall {

// 5x7 bitmap glyph rows (5 bits wide, 7 rows tall).
inline const uint8_t* glyph_5x7(char raw_ch) {
    const unsigned char ch = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(raw_ch)));
    static constexpr uint8_t SPACE[7] = {0, 0, 0, 0, 0, 0, 0};
    static constexpr uint8_t COLON[7] = {0, 4, 4, 0, 4, 4, 0};
    static constexpr uint8_t DASH[7]  = {0, 0, 0, 31, 0, 0, 0};
    static constexpr uint8_t SLASH[7] = {1, 2, 2, 4, 8, 8, 16};
    static constexpr uint8_t DOT[7]   = {0, 0, 0, 0, 0, 12, 12};
    static constexpr uint8_t LBRK[7]  = {14, 8, 8, 8, 8, 8, 14};
    static constexpr uint8_t RBRK[7]  = {14, 2, 2, 2, 2, 2, 14};
    static constexpr uint8_t EXCL[7]  = {4, 4, 4, 4, 4, 0, 4};
    static constexpr uint8_t PLUS[7]  = {0, 4, 4, 31, 4, 4, 0};
    static constexpr uint8_t APOS[7]  = {4, 4, 8, 0, 0, 0, 0};
    static constexpr uint8_t COMMA[7] = {0, 0, 0, 0, 4, 4, 8};
    static constexpr uint8_t QUEST[7] = {14, 17, 1, 2, 4, 0, 4};

    static constexpr uint8_t DIGITS[10][7] = {
        {14, 17, 19, 21, 25, 17, 14}, // 0
        {4, 12, 4, 4, 4, 4, 14},      // 1
        {14, 17, 1, 6, 8, 16, 31},    // 2
        {30, 1, 1, 14, 1, 1, 30},     // 3
        {2, 6, 10, 18, 31, 2, 2},     // 4
        {31, 16, 30, 1, 1, 17, 14},   // 5
        {14, 16, 30, 17, 17, 17, 14}, // 6
        {31, 1, 2, 4, 8, 8, 8},       // 7
        {14, 17, 17, 14, 17, 17, 14}, // 8
        {14, 17, 17, 15, 1, 1, 14},   // 9
    };

    static constexpr uint8_t LETTERS[26][7] = {
        {14, 17, 17, 31, 17, 17, 17}, // A
        {30, 17, 17, 30, 17, 17, 30}, // B
        {14, 17, 16, 16, 16, 17, 14}, // C
        {28, 18, 17, 17, 17, 18, 28}, // D
        {31, 16, 16, 30, 16, 16, 31}, // E
        {31, 16, 16, 30, 16, 16, 16}, // F
        {14, 17, 16, 23, 17, 17, 15}, // G
        {17, 17, 17, 31, 17, 17, 17}, // H
        {14, 4, 4, 4, 4, 4, 14},      // I
        {7, 2, 2, 2, 18, 18, 12},     // J
        {17, 18, 20, 24, 20, 18, 17}, // K
        {16, 16, 16, 16, 16, 16, 31}, // L
        {17, 27, 21, 21, 17, 17, 17}, // M
        {17, 25, 21, 19, 17, 17, 17}, // N
        {14, 17, 17, 17, 17, 17, 14}, // O
        {30, 17, 17, 30, 16, 16, 16}, // P
        {14, 17, 17, 17, 21, 18, 13}, // Q
        {30, 17, 17, 30, 20, 18, 17}, // R
        {15, 16, 16, 14, 1, 1, 30},   // S
        {31, 4, 4, 4, 4, 4, 4},       // T
        {17, 17, 17, 17, 17, 17, 14}, // U
        {17, 17, 17, 17, 17, 10, 4},  // V
        {17, 17, 17, 21, 21, 27, 17}, // W
        {17, 17, 10, 4, 10, 17, 17},  // X
        {17, 17, 10, 4, 4, 4, 4},     // Y
        {31, 1, 2, 4, 8, 16, 31},     // Z
    };

    if (ch >= '0' && ch <= '9') return DIGITS[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return LETTERS[ch - 'A'];
    switch (ch) {
        case ':': return COLON;
        case '-': return DASH;
        case '/': return SLASH;
        case '.': return DOT;
        case '[': return LBRK;
        case ']': return RBRK;
        case '!': return EXCL;
        case '+': return PLUS;
        case '\'': return APOS;
        case ',': return COMMA;
        case '?': return QUEST;
        default:  return SPACE;
    }
}

template <typename DrawRectFn>
void draw_pixel_text(int x, int y, int scale, const char* text, DrawRectFn&& draw_rect) {
    if (!text) return;
    int cursor_x = x;
    const int s = (scale < 1) ? 1 : scale;
    for (const char* p = text; *p != '\0'; ++p) {
        const uint8_t* rows = glyph_5x7(*p);
        for (int r = 0; r < 7; ++r) {
            const uint8_t bits = rows[r];
            for (int c = 0; c < 5; ++c) {
                if ((bits & (1u << (4 - c))) != 0u) {
                    draw_rect(cursor_x + c * s, y + r * s, s, s);
                }
            }
        }
        cursor_x += 6 * s;
    }
}

} // namespace mall
