RTC_DATA_ATTR int boots = 0;
void setup(){ Serial.begin(115200); boots++; Serial.println(boots); esp_sleep_enable_timer_wakeup(5000000ULL); esp_deep_sleep_start(); }
void loop(){}
