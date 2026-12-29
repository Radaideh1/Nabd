#include <WiFi.h>
#include <WebServer.h>
WebServer server(80);
void setup(){ server.on("/", [](){ server.send(200,"text/plain","hi"); }); server.begin(); }
void loop(){ server.handleClient(); }
