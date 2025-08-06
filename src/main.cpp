#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LITTLEFS.h>
#include "DNSServer.h"

// AP mode settings
const char* ap_ssid = "ESP32-Oscilloscope-Setup";
const byte DNS_PORT = 53;
DNSServer dnsServer;

// Web server and WebSocket
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// Functions prototypes
void startAP();
void startSTA();

void onWsEvent(AsyncWebSocket * server, AsyncWebSocketClient * client, AwsEventType type, void * arg, uint8_t *data, size_t len){
  if(type == WS_EVT_CONNECT){
    Serial.println("Websocket client connection received");
  } else if(type == WS_EVT_DISCONNECT){
    Serial.println("Client disconnected");
  } else if(type == WS_EVT_DATA){
    Serial.println("Received data");
  }
}

void setup() {
  Serial.begin(115200);

  if(!LITTLEFS.begin()){
    Serial.println("An Error has occurred while mounting LITTLEFS");
    return;
  }

  // Check for saved credentials
  if (LITTLEFS.exists("/ssid.txt") && LITTLEFS.exists("/password.txt")) {
    startSTA();
  } else {
    startAP();
  }

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(LITTLEFS, "/index.html", "text/html");
  });

  server.on("/wifi", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(LITTLEFS, "/wifi.html", "text/html");
  });

  server.on("/scan", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "[";
    int n = WiFi.scanNetworks();
    if (n == 0) {
      json += "]";
    } else {
      for (int i = 0; i < n; ++i) {
        json += "{\"ssid\":\"";
        json += WiFi.SSID(i);
        json += "\"}";
        if (i < n - 1) {
          json += ",";
        }
      }
      json += "]";
    }
    request->send(200, "application/json", json);
  });

  server.on("/wifisave", HTTP_POST, [](AsyncWebServerRequest *request) {
    String ssid;
    String password;

    if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
      ssid = request->getParam("ssid", true)->value();
      password = request->getParam("password", true)->value();

      File ssidFile = LITTLEFS.open("/ssid.txt", "w");
      File passwordFile = LITTLEFS.open("/password.txt", "w");

      ssidFile.print(ssid);
      passwordFile.print(password);

      ssidFile.close();
      passwordFile.close();

      request->send(200, "text/plain", "Credentials saved. Restarting...");
      delay(1000);
      ESP.restart();
    } else {
      request->send(400, "text/plain", "Bad Request");
    }
  });

  server.serveStatic("/", LITTLEFS, "/");

  server.begin();
}

void loop() {
  if (WiFi.getMode() == WIFI_AP) {
    dnsServer.processNextRequest();
  }

  int adcValue = analogRead(34);
  ws.textAll(String(adcValue));
  delay(100);
}

void startSTA() {
  File ssidFile = LITTLEFS.open("/ssid.txt", "r");
  File passwordFile = LITTLEFS.open("/password.txt", "r");

  String ssid = ssidFile.readString();
  String password = passwordFile.readString();

  ssidFile.close();
  passwordFile.close();

  WiFi.begin(ssid.c_str(), password.c_str());
  Serial.println("Connecting to WiFi...");

  unsigned long startTime = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
    if (millis() - startTime > 15000) { // 15 seconds timeout
      Serial.println("\nFailed to connect. Starting AP mode.");
      startAP();
      return;
    }
  }

  Serial.println("\nConnected to WiFi!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void startAP() {
  WiFi.softAP(ap_ssid);
  Serial.print("AP IP address: ");
  Serial.println(WiFi.softAPIP());

  // Start DNS server for captive portal
  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());

  server.onNotFound([](AsyncWebServerRequest *request){
    request->redirect("/wifi");
  });
}
