#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>

#include <esp_sntp.h>

#include <LoRaLayer2.h>

#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>

#include <map>
#include <list>
#include <set>

#include "DisplayService.h"

#define TYPE_CONFIG 0xc0
#define TYPE_NODE 0x40
#define TYPE_SENSOR 0xf1
#define TYPE_CALIBRATE 0xca
#define TYPE_THRESHOLD 0x74
#define TYPE_ALERT 0xa1

#define PATH_CONFIG_DIR "/config"
#define PATH_HISTORY_DIR "/history"
#define PATH_SETTINGS "/config/settings"

/**
 * ==== INTERNAL STRUCTS ====
 */

struct SensorData
{
    float waterLevel;
    uint32_t rain;
};

struct NodeConfig
{
    float calibration;
    float threshold;
};

struct Node
{
    float calibration;
    float threshold;
    uint64_t lastUpdate = 0;
    File history;
};

struct Settings
{
    char ssid[64];
    char password[64];
    char url[256];
    char history[64];
    char alert[64];
};

/**
 * ==== END INTERNAL STRUCTS ====
 */

/**
 * ==== WEBSOCKET DATA STRUCTS ====
 */

struct AlertData
{
    uint32_t type = TYPE_ALERT;
    uint32_t node;
    float waterLevel;
    float waterLevelCalibrated;
};

struct NodeData
{
    uint32_t node;
    uint32_t online = 0;
    float calibration;
    float threshold;
};

struct NodeStatusData
{
    uint32_t type = TYPE_NODE;
    uint32_t count;
    NodeData nodes[256];
};

struct FloodData
{
    uint32_t type = TYPE_SENSOR;
    uint32_t node;
    float waterLevel;
    float waterLevelCalibrated;
    uint32_t rain;
    uint8_t padding[4];
    uint64_t time;
};

struct CalibrateData
{
    uint32_t type = TYPE_CALIBRATE;
    uint32_t node;
    float calibration;
};

struct ThresholdData
{
    uint32_t type = TYPE_THRESHOLD;
    uint32_t node;
    float threshold;
};

struct SettingsData
{
    uint32_t type = TYPE_CONFIG;
    Settings settings;
};

/**
 * ==== END WEBSOCKET DATA STRUCTS ====
 */

class FloodMonitor
{
public:
    FloodMonitor(char *nodeAddress);
    ~FloodMonitor();

    void initialize();

    void initializeLoRa(int cs, int reset, int dio, int freqMhz);
    void initializeAP();
    void initializeWiFi(char *ssid, char *password);

    void connectDisplay(DisplayService *displayService);
    void connectWebSocket(AsyncWebSocket *ws);

    void sendConfig();
    void updateNodes();
    void calibrateNode(uint32_t node, float calibration);
    void setNodeThreshold(uint32_t node, float threshold);

    File *getNodeHistory(uint32_t node);

    void loop();

private:
    char *nodeAddress;

    Preferences preferences;

    Settings settings;

    Layer1Class *layer1;
    LL2Class *layer2;

    DisplayService *display;
    AsyncWebSocket *webSocket;

    std::unordered_map<uint32_t, Node> nodes;
    uint64_t lastNodesUpdate = 0;

    void writeNodeHistory(uint32_t node, Node* nodeData, FloodData *floodData);
    void initializeNodeHistory(uint32_t node, Node *data);

    void saveSettings();
    void saveNodeConfig(uint32_t node);

    void sendNodeData(uint32_t node, Node *data);
    void sendAlert(uint32_t node, float waterLevel, float waterLevelCalibrated);
};