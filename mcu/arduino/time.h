// SPDX-License-Identifier: GPL-3.0-or-later
// The clock of the processor. It begins in 1970 and is right as soon as a time server
// answered, see configTime().
#include <__net.h>

typedef long long time_t;
struct tm {
  int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
};
long __timeZone = 0; // seconds east of Greenwich

time_t time(time_t *to) {
  long long now = __net(__NET_TIME);
  if (now < 0) now = millis() / 1000;
  if (to) *to = now;
  return now;
}

int __daysIn(int year, int month) { // from 0
  if (month == 1) return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0 ? 29 : 28;
  return month == 3 || month == 5 || month == 8 || month == 10 ? 30 : 31;
}
struct tm *gmtime_r(const time_t *from, struct tm *to) {
  long long all = *from;
  long days = all / 86400;
  long rest = all % 86400;
  if (rest < 0) rest += 86400, days--;
  to->tm_hour = rest / 3600;
  to->tm_min = rest / 60 % 60;
  to->tm_sec = rest % 60;
  to->tm_wday = ((days + 4) % 7 + 7) % 7;
  int year = 1970;
  while (days < 0) days += __daysIn(--year, 1) + 337;
  while (days >= __daysIn(year, 1) + 337) days -= __daysIn(year++, 1) + 337;
  to->tm_yday = days;
  int month = 0;
  while (days >= __daysIn(year, month)) days -= __daysIn(year, month++);
  to->tm_mday = days + 1;
  to->tm_mon = month;
  to->tm_year = year - 1900;
  to->tm_isdst = 0;
  return to;
}
struct tm *localtime_r(const time_t *from, struct tm *to) {
  time_t here = *from + __timeZone;
  return gmtime_r(&here, to);
}
struct tm __timeKept;
struct tm *localtime(const time_t *from) { return localtime_r(from, &__timeKept); }
struct tm *gmtime(const time_t *from) { return gmtime_r(from, &__timeKept); }
time_t mktime(struct tm *t) {
  long days = t->tm_mday - 1;
  int year = 1900 + t->tm_year;
  for (int y = 1970; y < year; y++) days += __daysIn(y, 1) + 337;
  for (int m = 0; m < t->tm_mon; m++) days += __daysIn(year, m);
  time_t all = (time_t)days * 86400 + t->tm_hour * 3600L + t->tm_min * 60 + t->tm_sec - __timeZone;
  localtime_r(&all, t);
  return all;
}
double difftime(time_t a, time_t b) { return a - b; }

String __timeText(const struct tm *t, const char *format = "%c") {
  const char *days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  const char *months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
  String text;
  char part[24];
  for (int i = 0; format[i]; i++) {
    if (format[i] != '%') {
      text += format[i];
      continue;
    }
    part[0] = 0;
    int twelve = t->tm_hour % 12 == 0 ? 12 : t->tm_hour % 12;
    switch (format[++i]) {
    case 'Y': snprintf(part, sizeof(part), "%d", 1900 + t->tm_year); break;
    case 'y': snprintf(part, sizeof(part), "%02d", t->tm_year % 100); break;
    case 'm': snprintf(part, sizeof(part), "%02d", t->tm_mon + 1); break;
    case 'd': snprintf(part, sizeof(part), "%02d", t->tm_mday); break;
    case 'e': snprintf(part, sizeof(part), "%2d", t->tm_mday); break;
    case 'H': snprintf(part, sizeof(part), "%02d", t->tm_hour); break;
    case 'I': snprintf(part, sizeof(part), "%02d", twelve); break;
    case 'M': snprintf(part, sizeof(part), "%02d", t->tm_min); break;
    case 'S': snprintf(part, sizeof(part), "%02d", t->tm_sec); break;
    case 'j': snprintf(part, sizeof(part), "%03d", t->tm_yday + 1); break;
    case 'w': snprintf(part, sizeof(part), "%d", t->tm_wday); break;
    case 'p': text += t->tm_hour < 12 ? "AM" : "PM"; break;
    case 'A': text += days[t->tm_wday]; break;
    case 'a': text += String(days[t->tm_wday]).substring(0, 3); break;
    case 'B': text += months[t->tm_mon]; break;
    case 'b':
    case 'h': text += String(months[t->tm_mon]).substring(0, 3); break;
    case 'T': text += __timeText(t, "%H:%M:%S"); break;
    case 'R': text += __timeText(t, "%H:%M"); break;
    case 'F': text += __timeText(t, "%Y-%m-%d"); break;
    case 'D':
    case 'x': text += __timeText(t, "%m/%d/%y"); break;
    case 'X': text += __timeText(t, "%H:%M:%S"); break;
    case 'c': text += __timeText(t, "%a %b %e %H:%M:%S %Y"); break;
    case 'Z': text += __timeZone == 0 ? "GMT" : ""; break;
    case 'n': text += "\n"; break;
    case '%': text += "%"; break;
    case 0: return text;
    default: __remark(String("A time cannot be shown with %") + format[i] + " in the simulator.");
    }
    text += part;
  }
  return text;
}
size_t strftime(char *to, size_t size, const char *format, const struct tm *t) {
  String text = __timeText(t, format);
  if (text.length() + 1 > size) return 0;
  strcpy(to, text.c_str());
  return text.length();
}
char *asctime(const struct tm *t) {
  static char text[32];
  strftime(text, sizeof(text), "%a %b %e %H:%M:%S %Y\n", t);
  return text;
}

void configTime(long zone, int summer, const char *server1, const char *server2 = nullptr, const char *server3 = nullptr) {
  __timeZone = zone + summer;
  __net(__NET_ASK_TIME);
}
// "CET-1CEST,M3.5.0,M10.5.0/3": only the first number counts here.
void __zone(const char *text) {
  int i = 0;
  if (text[0] == '<') while (text[i] && text[i++] != '>') { }
  else while (isAlpha(text[i])) i++;
  int sign = -1;
  if (text[i] == '-') sign = 1, i++;
  else if (text[i] == '+') i++;
  long hours = 0, minutes = 0;
  while (isDigit(text[i])) hours = hours * 10 + text[i++] - '0';
  if (text[i] == ':')
    for (i++; isDigit(text[i]);) minutes = minutes * 10 + text[i++] - '0';
  __timeZone = sign * (hours * 3600 + minutes * 60);
  if (text[i]) __remark("Summer time does not change the clock in the simulator: the time zone counts all year as in winter.");
}
void configTzTime(const char *zone, const char *server1, const char *server2 = nullptr, const char *server3 = nullptr) {
  __zone(zone);
  __net(__NET_ASK_TIME);
}
String __timeZoneText = "GMT0";
int setenv(const char *name, const char *value, int again) {
  if (strcmp(name, "TZ") == 0) __timeZoneText = value;
  return 0;
}
void tzset() { __zone(__timeZoneText.c_str()); }

bool getLocalTime(struct tm *to, uint32_t milliseconds = 5000) {
  unsigned long start = millis();
  for (;;) {
    time_t now;
    time(&now);
    localtime_r(&now, to);
    if (to->tm_year > 2016 - 1900) return true;
    if (millis() - start >= milliseconds) return false;
    delay(10);
  }
}
