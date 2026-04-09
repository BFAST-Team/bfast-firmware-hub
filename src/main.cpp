#include <Arduino.h>
#include <WiFi.h>
#include <SD.h>
#include <Preferences.h>

#include <esp_sntp.h>

#include <SSD1306Wire.h>

#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>

#include <set>
#include <list>

#include "FloodMonitor.h"

#define PIN_LORA_CS 18
#define PIN_LORA_RESET 23
#define PIN_LORA_DIO 26

#define PIN_OLED_SDA 21
#define PIN_OLED_SCL 22

#define PIN_SD_MISO 2
#define PIN_SD_CS 13
#define PIN_SD_SCK 14
#define PIN_SD_MOSI 15

#define LORA_FREQUENCY 433

char nodeAddress[9]; // 8 chars + null terminator

static SSD1306Wire display(0x3c, PIN_OLED_SDA, PIN_OLED_SCL);
static SPIClass sdCardSpi;

static FloodMonitor *floodMonitor;
static DisplayService *displayService;

static bool sdCardAvailable = false;

static AsyncWebServer webServer(80);
static AsyncWebSocket webSocket("/ws");

static const char *htmlContent PROGMEM = R"(
<!DOCTYPE html>
<html>
<head>
  <title>BFAST Hub</title>
</head>
<body>
  <h1>BFAST Hub</h1>
  <p>Please load the web app into an SD card.</p>
</body>
</html>
)";
static int htmlContentLength = strlen_P(htmlContent);

static bool shouldUpdateSettings = false;
static Settings settings;

void setupDisplay()
{
    display.init();
    display.flipScreenVertically();
    display.clear();
    display.display();

    displayService = new DisplayService(&display);
}

void showSplash()
{
    char bootLogoBuffer[32];
    display.setFont(ArialMT_Plain_24);
    const char *name = "BFAST";
    display.drawString(0, 0, name);
    int nameEnd = display.getStringWidth(name);
    display.setFont(ArialMT_Plain_10);
    display.drawString(nameEnd + 4, 0, "Hub");
    display.setFont(ArialMT_Plain_16);
    display.drawStringf(0, 28, bootLogoBuffer, "%s", nodeAddress);
    display.display();

    //displayService->dumpBuffer("splash.bin");

    delay(3000);
    display.clear();
    display.display();
}

void setupSD()
{
    sdCardSpi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    SD.begin(PIN_SD_CS, sdCardSpi);

    if (SD.cardType() == CARD_NONE)
    {
        displayService->displayNoSD();
        return;
    }

    sdCardAvailable = true;
}

void setupWeb()
{
    webSocket.onEvent(
        [](AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len)
        {
            if (type == WS_EVT_CONNECT)
            {
                Serial.println("WS: Client connected");
                client->ping();
                floodMonitor->sendConfig();
                floodMonitor->updateNodes();
            }
            else if (type == WS_EVT_DATA)
            {
                uint32_t type = data[0];

                Serial.printf("WS: Received message %08x\n", type);
                Serial.printf("Length: %d\n", len);
                Serial.printf("Data: %.*s\n", len, data);

                if (type == TYPE_CALIBRATE)
                {
                    struct CalibrateData *calibrate = (CalibrateData *)data;
                    floodMonitor->calibrateNode(calibrate->node, calibrate->calibration);
                }
                else if (type == TYPE_THRESHOLD)
                {
                    struct ThresholdData *threshold = (ThresholdData *)data;
                    floodMonitor->setNodeThreshold(threshold->node, threshold->threshold);
                }
                else if (type == TYPE_CONFIG)
                {
                    shouldUpdateSettings = true;
                    settings = ((SettingsData *)data)->settings;
                }
            }
            else if (type == WS_EVT_DISCONNECT)
            {
                Serial.println("WS: Client disconnected");
                webSocket.cleanupClients();
            }
        });

    if (sdCardAvailable)
    {
        AsyncStaticWebHandler *handler = new AsyncStaticWebHandler("/", SD, "/web/", "");
        handler->setDefaultFile("index.html");
        webServer.addHandler(handler);
        floodMonitor->connectWebSocket(&webSocket);
    }
    else
    {
        webServer.on(
            "/",
            HTTP_GET,
            [](AsyncWebServerRequest *request)
            { request->send(200, "text/html", (const uint8_t *)htmlContent, htmlContentLength); });
    }

    webServer.on(
        "/export",
        HTTP_GET,
        [](AsyncWebServerRequest *request)
        {
            const AsyncWebParameter *pNode = request->getParam("node");

            if (!pNode)
            {
                request->send(400, "text/plain", "Missing parameter");
                return;
            }

            const char *node = pNode->value().c_str();
            uint32_t nodeValue = 0;
            sscanf(node, "%08x", &nodeValue);

            char fileName[64];
            sprintf(fileName, "%s_history.csv", node);
            String filePath = "/history/" + String(fileName);

            if (SD.exists(filePath))
            {
                // chunked response for download
                AsyncWebServerResponse *response = request->beginChunkedResponse(
                    "application/octet-stream",
                    [filePath](uint8_t *data, size_t length, size_t filledLength) -> size_t
                    {
                        // create the file object each time per chunk since this whole
                        // thing is in a lambda func
                        File file = SD.open(filePath, FILE_READ);

                        size_t remaining = file.size() - filledLength;
                        if (!remaining)
                            return 0;
                        size_t len = std::min(length, remaining);
                        file.seek(filledLength);
                        size_t read = file.read(data, len);
                        file.close();

                        return read;
                    });
                response->addHeader("Content-Disposition", "attachment; filename=" + String(fileName));
                request->send(response);
            }
            else
            {
                request->send(404, "text/plain", "Node not found");
                return;
            }
        });

    webServer.addHandler(&webSocket);
    webServer.begin();
}

void setup()
{
    uint8_t mac[6];
    WiFi.macAddress(mac);

    sprintf(nodeAddress, "%02x%02x%02x%02x", mac[2], mac[3], mac[4], mac[5]);

    floodMonitor = new FloodMonitor(nodeAddress);

    Serial.begin(115200);
    Serial.printf("Total heap: %u\n", ESP.getHeapSize());
    Serial.printf("MAC: %02x%02x%02x%02x%02x%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    Serial.printf("ID: %s\n", nodeAddress);

    setupDisplay();
    showSplash();
    setupSD();

    if (sdCardAvailable)
    {
        floodMonitor->connectDisplay(displayService);
        floodMonitor->initialize();
        floodMonitor->initializeLoRa(PIN_LORA_CS, PIN_LORA_RESET, PIN_LORA_DIO, 433);

        setupWeb();
    }
}

void loop()
{
    if (sdCardAvailable)
    {
        if (shouldUpdateSettings)
        {
            webServer.end();
            webSocket.closeAll();

            esp_sntp_stop();

            Serial.printf("WiFi: %s, %s\n", settings.ssid, settings.password);
            floodMonitor->initializeWiFi(settings.ssid, settings.password);

            setupWeb();

            shouldUpdateSettings = false;
        }

        floodMonitor->loop();
        delay(100);
    }
    else
    {
        delay(3000);
    }

    // delay(1000);

    // broadcast datagram
    // struct Datagram data = {0xff, 0xff, 0xff, 0xff};
    // data.type = 0xff;
    // layer2->writeData(data, DATAGRAM_HEADER);

    // int l = 0;
    // display.clear();
    // for (String line : lineBuffer)
    // {
    //   display.drawString(0, l * 13, line);
    //   l++;
    // }
    // display.display();

    // uint8_t* nodePointer;
    // for (uint32_t node : nodes)
    // {
    //   memset(stringBuffer, 0, 256);
    //   nodePointer = (uint8_t*)&node;
    //   // Serial.printf("%02x%02x%02x%02x");
    //   display.drawStringf(0, currentY, stringBuffer, "%02x%02x%02x%02x", nodePointer[0], nodePointer[1], nodePointer[2], nodePointer[3]);
    //   currentY += 13;
    // }
    // display.display();

    // delay(1000);
}