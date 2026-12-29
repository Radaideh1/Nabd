// SPDX-License-Identifier: GPL-3.0-or-later
// Many LEDs with a chip inside, and the arithmetic with colours that belongs to them.
// Numbers from 0 to 255 stand for parts of one whole: a light, an angle, a place.

// --- Arithmetic ---

typedef uint8_t fract8;
typedef uint16_t accum88;

uint8_t scale8(uint8_t value, uint8_t scale) { return value * (scale + 1) >> 8; }
uint8_t __part8(uint8_t value, uint8_t scale) { return value * (scale + 1) >> 8; } // the same, for classes with a function of this name
// Never quite dark.
uint8_t scale8_video(uint8_t value, uint8_t scale) { return (value * scale >> 8) + (value && scale ? 1 : 0); }
uint16_t scale16(uint16_t value, uint16_t scale) { return (uint32_t)value * ((uint32_t)scale + 1) >> 16; }
uint16_t scale16by8(uint16_t value, uint8_t scale) { return (uint32_t)value * (scale + 1) >> 8; }
uint8_t qadd8(uint8_t a, uint8_t b) { return min(a + b, 255); }
uint8_t qsub8(uint8_t a, uint8_t b) { return max(a - b, 0); }
uint8_t qmul8(uint8_t a, uint8_t b) { return min(a * b, 255); }
uint8_t add8(uint8_t a, uint8_t b) { return a + b; }
uint8_t sub8(uint8_t a, uint8_t b) { return a - b; }
uint8_t avg8(uint8_t a, uint8_t b) { return (a + b) >> 1; }
uint8_t abs8(int8_t a) { return a < 0 ? -a : a; }
uint8_t addmod8(uint8_t a, uint8_t b, uint8_t m) { return (uint8_t)(a + b) % m; }
uint8_t mod8(uint8_t a, uint8_t m) { return a % m; }
uint8_t dim8_raw(uint8_t x) { return scale8(x, x); }
uint8_t dim8_video(uint8_t x) { return scale8_video(x, x); }
uint8_t brighten8_raw(uint8_t x) { return 255 - scale8(255 - x, 255 - x); }
uint8_t lerp8by8(uint8_t a, uint8_t b, fract8 part) { return b > a ? a + scale8(b - a, part) : a - scale8(a - b, part); }
uint16_t lerp16by16(uint16_t a, uint16_t b, uint16_t part) { return b > a ? a + scale16(b - a, part) : a - scale16(a - b, part); }
uint8_t blend8(uint8_t a, uint8_t b, uint8_t part) { return (a * (255 - part) + b * part + 127) / 255; }
uint8_t map8(uint8_t in, uint8_t from, uint8_t to) { return from + scale8(in, to - from); }

// One turn has 256 steps, or 65536.
uint8_t sin8(uint8_t angle) { return sin(angle * TWO_PI / 256) * 127.5 + 128; }
uint8_t cos8(uint8_t angle) { return sin8(angle + 64); }
int16_t sin16(uint16_t angle) { return round(sin(angle * TWO_PI / 65536) * 32645); }
int16_t cos16(uint16_t angle) { return sin16(angle + 16384); }
uint8_t triwave8(uint8_t in) { return (in & 0x80 ? 255 - in : in) << 1; }
uint8_t ease8InOutQuad(uint8_t in) {
  uint8_t half = in & 0x80 ? 255 - in : in, all = scale8(half, half) << 1;
  return in & 0x80 ? 255 - all : all;
}
uint8_t ease8InOutCubic(uint8_t in) {
  int square = scale8(in, in), cube = scale8(square, in);
  return min(3 * square - 2 * cube, 255);
}
uint8_t ease8InOutApprox(uint8_t in) { return ease8InOutCubic(in); }
uint8_t quadwave8(uint8_t in) { return ease8InOutQuad(triwave8(in)); }
uint8_t cubicwave8(uint8_t in) { return ease8InOutCubic(triwave8(in)); }
uint8_t squarewave8(uint8_t in, uint8_t width = 128) { return in < width || width == 255 ? 255 : 0; }

// So many turns in a minute. Numbers from 256 on are in 256ths of a turn.
uint16_t beat16(accum88 beats, uint32_t start = 0) { return (millis() - start) * (uint64_t)((beats < 256 ? beats << 8 : beats) * 280) >> 16; }
uint8_t beat8(accum88 beats, uint32_t start = 0) { return beat16(beats, start) >> 8; }
uint8_t beatsin8(accum88 beats, uint8_t low = 0, uint8_t high = 255, uint32_t start = 0, uint8_t shift = 0) { return low + scale8(sin8(beat8(beats, start) + shift), high - low); }
uint16_t beatsin16(accum88 beats, uint16_t low = 0, uint16_t high = 65535, uint32_t start = 0, uint16_t shift = 0) {
  return low + scale16(sin16(beat16(beats, start) + shift) + 32768, high - low);
}

uint16_t __seed16 = 1337;
uint16_t random16() { return __seed16 = __seed16 * 2053 + 13849; }
uint16_t random16(uint16_t below) { return (uint32_t)random16() * below >> 16; }
uint16_t random16(uint16_t from, uint16_t below) { return from + random16(below - from); }
uint8_t random8() {
  uint16_t r = random16();
  return (r & 0xFF) + (r >> 8);
}
uint8_t random8(uint8_t below) { return random8() * below >> 8; }
uint8_t random8(uint8_t from, uint8_t below) { return from + random8(below - from); }
void random16_set_seed(uint16_t seed) { __seed16 = seed; }
void random16_add_entropy(uint16_t more) { __seed16 += more; }
uint16_t random16_get_seed() { return __seed16; }

// --- Colours ---

// Hue 0 is red, 32 orange, 64 yellow, 96 green, 128 aqua, 160 blue, 192 purple, 224 pink.
struct CHSV {
  uint8_t h, s, v;
  CHSV() { }
  CHSV(uint8_t hue, uint8_t saturation, uint8_t value) : h(hue), s(saturation), v(value) { }
  CHSV &setHSV(uint8_t hue, uint8_t saturation, uint8_t value) {
    h = hue;
    s = saturation;
    v = value;
    return *this;
  }
};
enum HSVHue { HUE_RED = 0, HUE_ORANGE = 32, HUE_YELLOW = 64, HUE_GREEN = 96, HUE_AQUA = 128, HUE_BLUE = 160, HUE_PURPLE = 192, HUE_PINK = 224 };

struct CRGB {
  uint8_t r, g, b;

  enum HTMLColorCode {
    AliceBlue = 0xF0F8FF, Amethyst = 0x9966CC, AntiqueWhite = 0xFAEBD7, Aqua = 0x00FFFF, Aquamarine = 0x7FFFD4, Azure = 0xF0FFFF, Beige = 0xF5F5DC,
    Bisque = 0xFFE4C4, Black = 0x000000, BlanchedAlmond = 0xFFEBCD, Blue = 0x0000FF, BlueViolet = 0x8A2BE2, Brown = 0xA52A2A, BurlyWood = 0xDEB887,
    CadetBlue = 0x5F9EA0, Chartreuse = 0x7FFF00, Chocolate = 0xD2691E, Coral = 0xFF7F50, CornflowerBlue = 0x6495ED, Cornsilk = 0xFFF8DC,
    Crimson = 0xDC143C, Cyan = 0x00FFFF, DarkBlue = 0x00008B, DarkCyan = 0x008B8B, DarkGoldenrod = 0xB8860B, DarkGray = 0xA9A9A9, DarkGreen = 0x006400,
    DarkKhaki = 0xBDB76B, DarkMagenta = 0x8B008B, DarkOliveGreen = 0x556B2F, DarkOrange = 0xFF8C00, DarkOrchid = 0x9932CC, DarkRed = 0x8B0000,
    DarkSalmon = 0xE9967A, DarkSeaGreen = 0x8FBC8F, DarkSlateBlue = 0x483D8B, DarkSlateGray = 0x2F4F4F, DarkTurquoise = 0x00CED1,
    DarkViolet = 0x9400D3, DeepPink = 0xFF1493, DeepSkyBlue = 0x00BFFF, DimGray = 0x696969, DodgerBlue = 0x1E90FF, FireBrick = 0xB22222,
    FloralWhite = 0xFFFAF0, ForestGreen = 0x228B22, Fuchsia = 0xFF00FF, Gainsboro = 0xDCDCDC, GhostWhite = 0xF8F8FF, Gold = 0xFFD700,
    Goldenrod = 0xDAA520, Gray = 0x808080, Green = 0x008000, GreenYellow = 0xADFF2F, Honeydew = 0xF0FFF0, HotPink = 0xFF69B4, IndianRed = 0xCD5C5C,
    Indigo = 0x4B0082, Ivory = 0xFFFFF0, Khaki = 0xF0E68C, Lavender = 0xE6E6FA, LavenderBlush = 0xFFF0F5, LawnGreen = 0x7CFC00,
    LemonChiffon = 0xFFFACD, LightBlue = 0xADD8E6, LightCoral = 0xF08080, LightCyan = 0xE0FFFF, LightGreen = 0x90EE90, LightGrey = 0xD3D3D3,
    LightPink = 0xFFB6C1, LightSalmon = 0xFFA07A, LightSeaGreen = 0x20B2AA, LightSkyBlue = 0x87CEFA, LightSteelBlue = 0xB0C4DE, LightYellow = 0xFFFFE0,
    Lime = 0x00FF00, LimeGreen = 0x32CD32, Linen = 0xFAF0E6, Magenta = 0xFF00FF, Maroon = 0x800000, MediumAquamarine = 0x66CDAA, MediumBlue = 0x0000CD,
    MediumOrchid = 0xBA55D3, MediumPurple = 0x9370DB, MediumSeaGreen = 0x3CB371, MediumSlateBlue = 0x7B68EE, MediumSpringGreen = 0x00FA9A,
    MediumTurquoise = 0x48D1CC, MediumVioletRed = 0xC71585, MidnightBlue = 0x191970, MintCream = 0xF5FFFA, MistyRose = 0xFFE4E1, Moccasin = 0xFFE4B5,
    NavajoWhite = 0xFFDEAD, Navy = 0x000080, OldLace = 0xFDF5E6, Olive = 0x808000, OliveDrab = 0x6B8E23, Orange = 0xFFA500, OrangeRed = 0xFF4500,
    Orchid = 0xDA70D6, PaleGoldenrod = 0xEEE8AA, PaleGreen = 0x98FB98, PaleTurquoise = 0xAFEEEE, PaleVioletRed = 0xDB7093, PapayaWhip = 0xFFEFD5,
    PeachPuff = 0xFFDAB9, Peru = 0xCD853F, Pink = 0xFFC0CB, Plum = 0xDDA0DD, PowderBlue = 0xB0E0E6, Purple = 0x800080, Red = 0xFF0000,
    RosyBrown = 0xBC8F8F, RoyalBlue = 0x4169E1, SaddleBrown = 0x8B4513, Salmon = 0xFA8072, SandyBrown = 0xF4A460, SeaGreen = 0x2E8B57,
    Seashell = 0xFFF5EE, Sienna = 0xA0522D, Silver = 0xC0C0C0, SkyBlue = 0x87CEEB, SlateBlue = 0x6A5ACD, SlateGray = 0x708090, Snow = 0xFFFAFA,
    SpringGreen = 0x00FF7F, SteelBlue = 0x4682B4, Tan = 0xD2B48C, Teal = 0x008080, Thistle = 0xD8BFD8, Tomato = 0xFF6347, Turquoise = 0x40E0D0,
    Violet = 0xEE82EE, Wheat = 0xF5DEB3, White = 0xFFFFFF, WhiteSmoke = 0xF5F5F5, Yellow = 0xFFFF00, YellowGreen = 0x9ACD32, FairyLight = 0xFFE42D,
    FairyLightNCC = 0xFF9D2A
  };

  CRGB() { }
  CRGB(uint8_t red, uint8_t green, uint8_t blue) : r(red), g(green), b(blue) { }
  CRGB(uint32_t code) : r(code >> 16), g(code >> 8), b(code) { }
  CRGB(const CHSV &from) { setHSV(from.h, from.s, from.v); }

  CRGB &setRGB(uint8_t red, uint8_t green, uint8_t blue) {
    r = red;
    g = green;
    b = blue;
    return *this;
  }
  CRGB &setColorCode(uint32_t code) { return setRGB(code >> 16, code >> 8, code); }
  // A rainbow with a wide yellow, as the eye likes it: eight parts with 32 steps.
  CRGB &setHSV(uint8_t hue, uint8_t saturation, uint8_t value) {
    int step = (hue & 31) << 3, one = __part8(step, 85), two = __part8(step, 170);
    switch (hue >> 5) {
    case 0: setRGB(255 - one, one, 0); break;
    case 1: setRGB(171, 85 + one, 0); break;
    case 2: setRGB(171 - two, 170 + one, 0); break;
    case 3: setRGB(0, 255 - one, one); break;
    case 4: setRGB(0, 171 - two, 85 + two); break;
    case 5: setRGB(one, 0, 255 - one); break;
    case 6: setRGB(85 + one, 0, 171 - one); break;
    default: setRGB(170 + one, 0, 85 - one); break;
    }
    if (saturation != 255) {
      uint8_t white = scale8_video(255 - saturation, 255 - saturation);
      if (saturation == 0) setRGB(255, 255, 255);
      else setRGB(__part8(r, 255 - white) + white, __part8(g, 255 - white) + white, __part8(b, 255 - white) + white);
    }
    if (value != 255) nscale8(scale8_video(value, value));
    if (value == 0) setRGB(0, 0, 0);
    return *this;
  }
  CRGB &setHue(uint8_t hue) { return setHSV(hue, 255, 255); }

  uint8_t &operator[](int i) {
    if (i == 0) return r;
    if (i == 1) return g;
    return b;
  }
  CRGB &operator+=(const CRGB &other) { return setRGB(qadd8(r, other.r), qadd8(g, other.g), qadd8(b, other.b)); }
  CRGB &operator-=(const CRGB &other) { return setRGB(qsub8(r, other.r), qsub8(g, other.g), qsub8(b, other.b)); }
  CRGB &operator*=(uint8_t times) { return setRGB(qmul8(r, times), qmul8(g, times), qmul8(b, times)); }
  CRGB &operator/=(uint8_t parts) { return setRGB(r / parts, g / parts, b / parts); }
  CRGB &operator%=(uint8_t scale) { return nscale8_video(scale); }
  // The brighter of both, and the darker.
  CRGB &operator|=(const CRGB &other) { return setRGB(max(r, other.r), max(g, other.g), max(b, other.b)); }
  CRGB &operator&=(const CRGB &other) { return setRGB(min(r, other.r), min(g, other.g), min(b, other.b)); }
  bool operator==(const CRGB &other) const { return r == other.r && g == other.g && b == other.b; }
  bool operator!=(const CRGB &other) const { return r != other.r || g != other.g || b != other.b; }
  CRGB operator+(const CRGB &other) const { return CRGB(qadd8(r, other.r), qadd8(g, other.g), qadd8(b, other.b)); }
  CRGB operator-(const CRGB &other) const { return CRGB(qsub8(r, other.r), qsub8(g, other.g), qsub8(b, other.b)); }
  CRGB operator*(uint8_t times) const { return CRGB(qmul8(r, times), qmul8(g, times), qmul8(b, times)); }
  CRGB operator/(uint8_t parts) const { return CRGB(r / parts, g / parts, b / parts); }
  CRGB operator%(uint8_t scale) const { return CRGB(scale8_video(r, scale), scale8_video(g, scale), scale8_video(b, scale)); }
  CRGB operator-() const { return CRGB(255 - r, 255 - g, 255 - b); }
  explicit operator bool() const { return r || g || b; }

  CRGB &addToRGB(uint8_t more) { return setRGB(qadd8(r, more), qadd8(g, more), qadd8(b, more)); }
  CRGB &subtractFromRGB(uint8_t less) { return setRGB(qsub8(r, less), qsub8(g, less), qsub8(b, less)); }
  CRGB &nscale8(uint8_t scale) { return setRGB(__part8(r, scale), __part8(g, scale), __part8(b, scale)); }
  CRGB &nscale8_video(uint8_t scale) { return setRGB(scale8_video(r, scale), scale8_video(g, scale), scale8_video(b, scale)); }
  CRGB &fadeToBlackBy(uint8_t part) { return nscale8(255 - part); }
  CRGB &fadeLightBy(uint8_t part) { return nscale8_video(255 - part); }
  CRGB scale8(uint8_t scale) const { return CRGB(__part8(r, scale), __part8(g, scale), __part8(b, scale)); }
  CRGB lerp8(const CRGB &other, fract8 part) const { return CRGB(lerp8by8(r, other.r, part), lerp8by8(g, other.g, part), lerp8by8(b, other.b, part)); }
  uint8_t getLuma() const { return __part8(r, 54) + __part8(g, 183) + __part8(b, 18); }
  uint8_t getAverageLight() const { return __part8(r, 85) + __part8(g, 85) + __part8(b, 85); }
  uint32_t as_uint32_t() const { return 0xFF000000 | (uint32_t)r << 16 | (uint32_t)g << 8 | b; }
};

void hsv2rgb_rainbow(const CHSV &from, CRGB &to) { to = from; }
void hsv2rgb_rainbow(const CHSV *from, CRGB *to, int count) {
  for (int i = 0; i < count; i++) to[i] = from[i];
}
CRGB blend(const CRGB &a, const CRGB &b, fract8 part) { return CRGB(blend8(a.r, b.r, part), blend8(a.g, b.g, part), blend8(a.b, b.b, part)); }
CRGB &nblend(CRGB &a, const CRGB &b, fract8 part) {
  a = blend(a, b, part);
  return a;
}
void nblend(CRGB *a, CRGB *b, uint16_t count, fract8 part) {
  for (int i = 0; i < count; i++) a[i] = blend(a[i], b[i], part);
}

void fill_solid(CRGB *leds, int count, const CRGB &color) {
  for (int i = 0; i < count; i++) leds[i] = color;
}
void fill_rainbow(CRGB *leds, int count, uint8_t hue, uint8_t step = 5) {
  for (int i = 0; i < count; i++) {
    leds[i].setHSV(hue, 240, 255);
    hue += step;
  }
}
void fill_rainbow_circular(CRGB *leds, int count, uint8_t hue, bool reversed = false) {
  for (int i = 0; i < count; i++) leds[i].setHSV(hue + (reversed ? -1 : 1) * i * 256 / count, 240, 255);
}
void fill_gradient_RGB(CRGB *leds, uint16_t from, CRGB first, uint16_t to, CRGB last) {
  if (to < from) return fill_gradient_RGB(leds, to, last, from, first);
  int way = to > from ? to - from : 1;
  for (int i = from; i <= to; i++) {
    int at = i - from;
    leds[i] = CRGB(first.r + (last.r - first.r) * at / way, first.g + (last.g - first.g) * at / way, first.b + (last.b - first.b) * at / way);
  }
}
void fill_gradient_RGB(CRGB *leds, uint16_t count, const CRGB &a, const CRGB &b) { fill_gradient_RGB(leds, 0, a, count - 1, b); }
void fill_gradient_RGB(CRGB *leds, uint16_t count, const CRGB &a, const CRGB &b, const CRGB &c) {
  fill_gradient_RGB(leds, 0, a, count / 2, b);
  fill_gradient_RGB(leds, count / 2, b, count - 1, c);
}
void nscale8(CRGB *leds, uint16_t count, uint8_t scale) {
  for (int i = 0; i < count; i++) leds[i].nscale8(scale);
}
void nscale8_video(CRGB *leds, uint16_t count, uint8_t scale) {
  for (int i = 0; i < count; i++) leds[i].nscale8_video(scale);
}
void fadeToBlackBy(CRGB *leds, uint16_t count, uint8_t part) { nscale8(leds, count, 255 - part); }
void fadeLightBy(CRGB *leds, uint16_t count, uint8_t part) { nscale8_video(leds, count, 255 - part); }
void fadeUsingColor(CRGB *leds, uint16_t count, const CRGB &mask) {
  for (int i = 0; i < count; i++) leds[i] = CRGB(scale8(leds[i].r, mask.r), scale8(leds[i].g, mask.g), scale8(leds[i].b, mask.b));
}
void blur1d(CRGB *leds, uint16_t count, fract8 amount) {
  uint8_t keep = 255 - amount, seep = amount >> 1;
  CRGB before(0, 0, 0);
  for (int i = 0; i < count; i++) {
    CRGB part = leds[i].scale8(seep);
    leds[i].nscale8(keep);
    leds[i] += before;
    if (i) leds[i - 1] += part;
    before = part;
  }
}
// Black, red, yellow, white, as something that glows.
CRGB HeatColor(uint8_t heat) {
  uint8_t part = scale8_video(heat, 191), ramp = (part & 63) << 2;
  if (part & 128) return CRGB(255, 255, ramp);
  if (part & 64) return CRGB(255, ramp, 0);
  return CRGB(ramp, 0, 0);
}

// --- Palettes: sixteen colours, and those between them ---

enum TBlendType { NOBLEND = 0, LINEARBLEND = 1 };

struct CRGBPalette16 {
  CRGB entries[16];
  CRGBPalette16() { }
  CRGBPalette16(const CRGB &all) { fill_solid(entries, 16, all); }
  CRGBPalette16(const CRGB &a, const CRGB &b) { fill_gradient_RGB(entries, 16, a, b); }
  CRGBPalette16(const CRGB &a, const CRGB &b, const CRGB &c) { fill_gradient_RGB(entries, 16, a, b, c); }
  CRGBPalette16(const CRGB &a, const CRGB &b, const CRGB &c, const CRGB &d) {
    fill_gradient_RGB(entries, 0, a, 5, b);
    fill_gradient_RGB(entries, 5, b, 10, c);
    fill_gradient_RGB(entries, 10, c, 15, d);
  }
  CRGBPalette16(const CRGB &c0, const CRGB &c1, const CRGB &c2, const CRGB &c3, const CRGB &c4, const CRGB &c5, const CRGB &c6, const CRGB &c7,
                const CRGB &c8, const CRGB &c9, const CRGB &c10, const CRGB &c11, const CRGB &c12, const CRGB &c13, const CRGB &c14, const CRGB &c15) {
    entries[0] = c0; entries[1] = c1; entries[2] = c2; entries[3] = c3; entries[4] = c4; entries[5] = c5; entries[6] = c6; entries[7] = c7;
    entries[8] = c8; entries[9] = c9; entries[10] = c10; entries[11] = c11; entries[12] = c12; entries[13] = c13; entries[14] = c14; entries[15] = c15;
  }
  CRGB &operator[](int i) { return entries[i & 15]; }
};

CRGB ColorFromPalette(const CRGBPalette16 &palette, uint8_t index, uint8_t brightness = 255, TBlendType blending = LINEARBLEND) {
  CRGB now = palette.entries[index >> 4];
  if (blending != NOBLEND && (index & 15)) {
    uint8_t part = (index & 15) << 4;
    CRGB after = palette.entries[((index >> 4) + 1) & 15];
    now.setRGB(scale8(now.r, 255 - part) + scale8(after.r, part), scale8(now.g, 255 - part) + scale8(after.g, part), scale8(now.b, 255 - part) + scale8(after.b, part));
  }
  if (brightness != 255) now.nscale8_video(brightness);
  return now;
}
void fill_palette(CRGB *leds, uint16_t count, uint8_t index, uint8_t step, const CRGBPalette16 &palette, uint8_t brightness = 255, TBlendType blending = LINEARBLEND) {
  for (int i = 0; i < count; i++) {
    leds[i] = ColorFromPalette(palette, index, brightness, blending);
    index += step;
  }
}
// Each colour goes a few steps nearer to the other palette.
void nblendPaletteTowardPalette(CRGBPalette16 &now, CRGBPalette16 &target, uint8_t most = 24) {
  int changes = 0;
  for (int i = 0; i < 48; i++) {
    uint8_t &a = now.entries[i / 3][i % 3];
    uint8_t b = target.entries[i / 3][i % 3];
    if (a == b) continue;
    if (a < b) a++;
    else a -= a - b > 1 ? 2 : 1;
    if (++changes >= most) return;
  }
}

const CRGBPalette16 RainbowColors_p(CHSV(0, 255, 255), CHSV(16, 255, 255), CHSV(32, 255, 255), CHSV(48, 255, 255), CHSV(64, 255, 255), CHSV(80, 255, 255), CHSV(96, 255, 255), CHSV(112, 255, 255),
                                    CHSV(128, 255, 255), CHSV(144, 255, 255), CHSV(160, 255, 255), CHSV(176, 255, 255), CHSV(192, 255, 255), CHSV(208, 255, 255), CHSV(224, 255, 255), CHSV(240, 255, 255));
const CRGBPalette16 RainbowStripeColors_p(CHSV(0, 255, 255), CRGB::Black, CHSV(32, 255, 255), CRGB::Black, CHSV(64, 255, 255), CRGB::Black, CHSV(96, 255, 255), CRGB::Black,
                                          CHSV(128, 255, 255), CRGB::Black, CHSV(160, 255, 255), CRGB::Black, CHSV(192, 255, 255), CRGB::Black, CHSV(224, 255, 255), CRGB::Black);
const CRGBPalette16 PartyColors_p(0x5500AB, 0x84007C, 0xB5004B, 0xE5001B, 0xE81700, 0xB84700, 0xAB7700, 0xABAB00, 0xAB5500, 0xDD2200, 0xF2000E, 0xC2003E, 0x8F0071, 0x5F00A1, 0x2F00D0, 0x0007F9);
const CRGBPalette16 HeatColors_p(0x000000, 0x330000, 0x660000, 0x990000, 0xCC0000, 0xFF0000, 0xFF3300, 0xFF6600, 0xFF9900, 0xFFCC00, 0xFFFF00, 0xFFFF33, 0xFFFF66, 0xFFFF99, 0xFFFFCC, 0xFFFFFF);
const CRGBPalette16 LavaColors_p(CRGB::Black, CRGB::Maroon, CRGB::Black, CRGB::Maroon, CRGB::DarkRed, CRGB::DarkRed, CRGB::Maroon, CRGB::DarkRed,
                                 CRGB::DarkRed, CRGB::DarkRed, CRGB::Red, CRGB::Orange, CRGB::White, CRGB::Orange, CRGB::Red, CRGB::DarkRed);
const CRGBPalette16 OceanColors_p(CRGB::MidnightBlue, CRGB::DarkBlue, CRGB::MidnightBlue, CRGB::Navy, CRGB::DarkBlue, CRGB::MediumBlue, CRGB::SeaGreen, CRGB::Teal,
                                  CRGB::CadetBlue, CRGB::Blue, CRGB::DarkCyan, CRGB::CornflowerBlue, CRGB::Aquamarine, CRGB::SeaGreen, CRGB::Aqua, CRGB::LightSkyBlue);
const CRGBPalette16 ForestColors_p(CRGB::DarkGreen, CRGB::DarkGreen, CRGB::DarkOliveGreen, CRGB::DarkGreen, CRGB::Green, CRGB::ForestGreen, CRGB::OliveDrab, CRGB::Green,
                                   CRGB::SeaGreen, CRGB::MediumAquamarine, CRGB::LimeGreen, CRGB::YellowGreen, CRGB::LightGreen, CRGB::LawnGreen, CRGB::MediumAquamarine, CRGB::ForestGreen);
const CRGBPalette16 CloudColors_p(CRGB::Blue, CRGB::DarkBlue, CRGB::DarkBlue, CRGB::DarkBlue, CRGB::DarkBlue, CRGB::DarkBlue, CRGB::DarkBlue, CRGB::DarkBlue,
                                  CRGB::Blue, CRGB::DarkBlue, CRGB::SkyBlue, CRGB::SkyBlue, CRGB::LightBlue, CRGB::White, CRGB::LightBlue, CRGB::SkyBlue);

// --- The strips ---

// Which colour goes first. NEOPIXEL is always GRB, all others are RGB if nothing is named.
enum EOrder { RGB = 0x0A, RBG = 0x11, GRB = 0x42, GBR = 0x50, BRG = 0x81, BGR = 0x88 };
// They all listen in the same way.
enum __Chips { NEOPIXEL, WS2812, WS2812B, WS2811, WS2813, WS2815, WS2852, SK6812, SK6822, PL9823, WS2811_400, GS1903, UCS1903, UCS1903B, TM1803, TM1804, TM1809, SM16703 };
enum LEDColorCorrection { TypicalSMD5050 = 0xFFB0F0, TypicalLEDStrip = 0xFFB0F0, Typical8mmPixel = 0xFFE08C, TypicalPixelString = 0xFFE08C, UncorrectedColor = 0xFFFFFF };
enum ColorTemperature {
  Candle = 0xFF9329, Tungsten40W = 0xFFC58F, Tungsten100W = 0xFFD6AA, Halogen = 0xFFF1E0, CarbonArc = 0xFFFAF4, HighNoonSun = 0xFFFFFB, DirectSunlight = 0xFFFFFF,
  OvercastSky = 0xC9E2FF, ClearBlueSky = 0x409CFF, UncorrectedTemperature = 0xFFFFFF
};

class CLEDController {
public:
  CLEDController &setCorrection(const CRGB &correction) {
    correction_ = correction;
    return *this;
  }
  CLEDController &setTemperature(const CRGB &temperature) {
    temperature_ = temperature;
    return *this;
  }
  CLEDController &setDither(uint8_t mode = 1) { return *this; } // there is none here
  CLEDController &setLeds(CRGB *leds, int count) {
    leds_ = leds;
    if (count > size_) {
      delete[] bytes_;
      bytes_ = new uint8_t[3 * count];
      size_ = count;
    }
    count_ = count;
    return *this;
  }
  CRGB *leds() { return leds_; }
  int size() { return count_; }
  CRGB &operator[](int i) { return leds_[i]; }
  void clearLedData() { fill_solid(leds_, count_, CRGB::Black); }
  void showLeds(uint8_t brightness = 255) { send_(leds_, 1, brightness); }
  void showColor(const CRGB &color, uint8_t brightness = 255) {
    CRGB one = color;
    send_(&one, 0, brightness);
  }

  void __use(int pin, int order) {
    pin_ = pin;
    order_ = order;
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  // Milliwatts at full brightness, as the library estimates them.
  uint32_t __power() {
    uint32_t red = 0, green = 0, blue = 0;
    for (int i = 0; i < count_; i++) {
      red += leds_[i].r;
      green += leds_[i].g;
      blue += leds_[i].b;
    }
    return (red * 80 >> 8) + (green * 55 >> 8) + (blue * 75 >> 8) + 5 * count_;
  }

private:
  static uint8_t part_(uint8_t a, uint8_t b, uint8_t brightness) { return a && b ? (uint32_t)(a + 1) * (b + 1) * brightness >> 16 : 0; }
  void send_(const CRGB *from, int step, uint8_t brightness) {
    uint8_t scales[3];
    scales[0] = part_(correction_.r, temperature_.r, brightness);
    scales[1] = part_(correction_.g, temperature_.g, brightness);
    scales[2] = part_(correction_.b, temperature_.b, brightness);
    int first = order_ >> 6, second = order_ >> 3 & 7, third = order_ & 7, a = scales[first] + 1, b = scales[second] + 1, c = scales[third] + 1;
    const uint8_t *in = (const uint8_t *)from;
    uint8_t *to = bytes_;
    for (int i = 0; i < count_; i++) {
      to[0] = in[first] * a >> 8;
      to[1] = in[second] * b >> 8;
      to[2] = in[third] * c >> 8;
      to += 3;
      in += 3 * step;
    }
    __lights(pin_, bytes_, 3 * count_);
  }
  CRGB *leds_ = nullptr;
  uint8_t *bytes_ = nullptr;
  int count_ = 0, size_ = 0, pin_ = -1, order_ = RGB;
  CRGB correction_ = CRGB(255, 255, 255), temperature_ = CRGB(255, 255, 255);
};

void __wait(unsigned long milliseconds) { delay(milliseconds); }

class CFastLED {
public:
  template <int CHIP, int PIN, int ORDER = -1> CLEDController &addLeds(CRGB *leds, int first, int count = 0) {
    if (used_ >= 8) {
      __remark("FastLED has room for 8 strips here.");
      used_ = 7;
    }
    CLEDController &one = all_[used_++];
    one.__use(PIN, CHIP == NEOPIXEL ? GRB : ORDER < 0 ? RGB : ORDER);
    if (count > 0) one.setLeds(leds + first, count); // a part of them
    else one.setLeds(leds, first);
    return one;
  }
  void setBrightness(uint8_t brightness) { brightness_ = brightness; }
  uint8_t getBrightness() { return brightness_; }
  void show() { show(brightness_); }
  void show(uint8_t brightness) {
    if (used_ == 0) __remark("FastLED.show() does nothing: FastLED.addLeds() is missing in setup().");
    if (most_ > 0) brightness = calculate_(brightness);
    for (int i = 0; i < used_; i++) all_[i].showLeds(brightness);
    shown_++;
    uint32_t now = millis();
    if (now - since_ >= 1000) {
      rate_ = shown_ * 1000 / (now - since_);
      shown_ = 0;
      since_ = now;
    }
  }
  void showColor(const CRGB &color) { showColor(color, brightness_); }
  void showColor(const CRGB &color, uint8_t brightness) {
    for (int i = 0; i < used_; i++) all_[i].showColor(color, brightness);
  }
  void clear(bool now = false) {
    clearData();
    if (now) showColor(CRGB(0, 0, 0), 0);
  }
  void clearData() {
    for (int i = 0; i < used_; i++) all_[i].clearLedData();
  }
  // Goes on showing them meanwhile.
  void delay(unsigned long milliseconds) {
    unsigned long start = millis();
    do {
      show();
      __wait(1);
    } while (millis() - start < milliseconds);
  }
  void setCorrection(const CRGB &correction) {
    for (int i = 0; i < used_; i++) all_[i].setCorrection(correction);
  }
  void setTemperature(const CRGB &temperature) {
    for (int i = 0; i < used_; i++) all_[i].setTemperature(temperature);
  }
  void setDither(uint8_t mode = 1) { }
  void setMaxRefreshRate(uint16_t rate, bool constrain = false) { }
  // It gets darker instead of taking more than that.
  void setMaxPowerInVoltsAndMilliamps(uint8_t volts, uint32_t milliamperes) { most_ = volts * milliamperes; }
  void setMaxPowerInMilliWatts(uint32_t milliwatts) { most_ = milliwatts; }
  uint16_t getFPS() { return rate_; }
  int count() { return used_; }
  int size() { return used_ > 0 ? all_[0].size() : 0; }
  CRGB *leds() { return used_ > 0 ? all_[0].leds() : nullptr; }
  CLEDController &operator[](int i) { return all_[i]; }

private:
  uint8_t calculate_(uint8_t brightness) {
    uint32_t power = 0;
    for (int i = 0; i < used_; i++) power += all_[i].__power();
    uint32_t wanted = power * brightness / 256;
    return wanted > most_ ? (uint32_t)brightness * most_ / wanted : brightness;
  }
  CLEDController all_[8];
  int used_ = 0;
  uint8_t brightness_ = 255;
  uint32_t most_ = 0, shown_ = 0, since_ = 0;
  uint16_t rate_ = 0;
};
CFastLED FastLED;

// --- Something from time to time, without waiting ---

#define EVERY_N_MILLISECONDS(N) if ([](uint32_t every) { static uint32_t last = millis(); if (millis() - last < every) return false; last = millis(); return true; }(N))
#define EVERY_N_MILLIS(N) EVERY_N_MILLISECONDS(N)
#define EVERY_N_SECONDS(N) EVERY_N_MILLISECONDS((N) * 1000UL)
#define EVERY_N_MINUTES(N) EVERY_N_MILLISECONDS((N) * 60000UL)
