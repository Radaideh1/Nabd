void pr(const char *s) { Serial.print(s ? s : "null"); Serial.print('|'); }
void setup() {
  Serial.begin(115200);
  char a[] = "  one, two,,three "; for (char *p = strtok(a, ", "); p; p = strtok(NULL, ", ")) pr(p);
  pr(strchr("hello", 'l')); pr(strrchr("hello", 'l')); pr(strstr("hello world", "o w")); pr(strstr("abc", "x")); pr(strchr("abc", 'z'));
  char b[20] = "ab"; strncat(b, "cdef", 2); pr(b); Serial.println(strcmp("a", "a"));
  char *end; Serial.print((int)strtol("  -42xyz", &end, 10)); pr(end); Serial.print((int)strtol("0x1F", NULL, 0)); Serial.print((int)strtol("077", NULL, 0)); Serial.print((int)strtol("101", NULL, 2)); Serial.print((int)strtol("99999999999", NULL, 10)); Serial.println((unsigned)strtoul("4000000000", NULL, 10));
  Serial.print(strtod("3.5e", &end)); pr(end); Serial.print(memcmp("abc", "abc", 3)); Serial.println(memcmp("abd", "abc", 3) > 0);
}
void loop() { }
