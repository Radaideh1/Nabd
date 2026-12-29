// SPDX-License-Identifier: GPL-3.0-or-later
// More functions for texts that are an array of char.

char *strchr(const char *text, int letter) {
  for (;; text++) {
    if (*text == (char)letter) return (char *)text;
    if (*text == 0) return nullptr;
  }
}
char *strrchr(const char *text, int letter) {
  char *last = nullptr;
  for (;; text++) {
    if (*text == (char)letter) last = (char *)text;
    if (*text == 0) return last;
  }
}
char *strstr(const char *text, const char *part) {
  size_t length = strlen(part);
  for (;; text++) {
    if (strncmp(text, part, length) == 0) return (char *)text;
    if (*text == 0) return nullptr;
  }
}
char *strtok_r(char *text, const char *between, char **rest) {
  if (text == nullptr) text = *rest;
  if (text == nullptr) return nullptr;
  while (*text != 0 && strchr(between, *text)) text++;
  if (*text == 0) {
    *rest = nullptr;
    return nullptr;
  }
  char *end = text;
  while (*end != 0 && !strchr(between, *end)) end++;
  if (*end != 0) {
    *end = 0;
    *rest = end + 1;
  } else {
    *rest = nullptr;
  }
  return text;
}
char *__rest = nullptr;
char *strtok(char *text, const char *between) { return strtok_r(text, between, &__rest); }
char *strncat(char *to, const char *from, size_t count) {
  char *end = to + strlen(to);
  while (count-- > 0 && *from != 0) *end++ = *from++;
  *end = 0;
  return to;
}
int strncasecmp(const char *a, const char *b, size_t count) {
  for (; count > 0; a++, b++, count--) {
    int different = tolower(*a) - tolower(*b);
    if (different != 0 || *a == 0) return different;
  }
  return 0;
}
int strcasecmp(const char *a, const char *b) { return strncasecmp(a, b, 0xFFFFFFFF); }
int memcmp(const void *a, const void *b, size_t count) {
  const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
  for (; count > 0; x++, y++, count--)
    if (*x != *y) return *x - *y;
  return 0;
}
unsigned long __digits(const char *text, char **end, int base, bool isSigned) {
  const char *at = text;
  while (isSpace(*at)) at++;
  bool negative = *at == '-';
  if (*at == '-' || *at == '+') at++;
  if ((base == 0 || base == 16) && at[0] == '0' && (at[1] == 'x' || at[1] == 'X')) at += 2, base = 16;
  if (base == 0) base = *at == '0' ? 8 : 10;
  unsigned long long value = 0;
  unsigned long long most = !isSigned ? 0xFFFFFFFFULL : negative ? 0x80000000ULL : 0x7FFFFFFFULL;
  const char *first = at;
  for (;; at++) {
    int digit = isDigit(*at) ? *at - '0' : isAlpha(*at) ? toupper(*at) - 'A' + 10 : 99;
    if (digit >= base) break;
    value = value * base + digit;
    if (value > most) value = most;
  }
  if (end != nullptr) *end = (char *)(at == first ? text : at);
  return negative ? 0 - (unsigned long)value : (unsigned long)value;
}
long strtol(const char *text, char **end, int base) { return (long)__digits(text, end, base, true); }
unsigned long strtoul(const char *text, char **end, int base) { return __digits(text, end, base, false); }
double strtod(const char *text, char **end) {
  const char *at = text;
  while (isSpace(*at)) at++;
  if (*at == '-' || *at == '+') at++;
  const char *first = at;
  while (isDigit(*at)) at++;
  if (*at == '.') at++;
  while (isDigit(*at)) at++;
  if (end != nullptr) *end = (char *)(at == first ? text : at);
  return atof(text);
}
float strtof(const char *text, char **end) { return strtod(text, end); }
char *utoa(unsigned int value, char *to, int base) {
  strcpy(to, String(value, base).c_str());
  return to;
}
char *itoa(int value, char *to, int base) {
  if (base != 10) return utoa((unsigned int)value, to, base);
  strcpy(to, String(value).c_str());
  return to;
}
char *ltoa(long value, char *to, int base) { return itoa(value, to, base); }
char *dtostrf(double value, int width, unsigned int digits, char *to) {
  String text = String(value, digits);
  int length = text.length(), spaces = abs(width) - length;
  char *at = to;
  if (width > 0)
    for (int i = 0; i < spaces; i++) *at++ = ' ';
  strcpy(at, text.c_str());
  at += length;
  if (width < 0)
    for (int i = 0; i < spaces; i++) *at++ = ' ';
  *at = 0;
  return to;
}

// Never writes more than the room, and always ends the text.
inline size_t strlcpy(char *to, const char *from, size_t room) {
  size_t length = strlen(from);
  if (room == 0) return length;
  size_t count = length < room ? length : room - 1;
  memcpy(to, from, count);
  to[count] = 0;
  return length;
}
