void blink(void* p){ for(;;){ digitalWrite(2,!digitalRead(2)); vTaskDelay(500 / portTICK_PERIOD_MS); } }
void setup(){ pinMode(2,OUTPUT); xTaskCreate(blink,"blink",2048,NULL,1,NULL); }
void loop(){ delay(1000); }
