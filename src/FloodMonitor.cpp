#include "FloodMonitor.h"

FloodMonitor::FloodMonitor(char *address)
{
    nodeAddress = address;
}

void printTime()
{
    // set time for sync
    time_t now;
    time(&now);
    char timeBuffer[64];

    setenv("TZ", "GMT-8", 1);
    tzset();

    struct tm timeInfo;
    localtime_r(&now, &timeInfo);

    strftime(timeBuffer, 64, "Time is: %c", &timeInfo);
    Serial.println(timeBuffer);
}

FloodMonitor::~FloodMonitor()
{
    // preferences.end();
}

void FloodMonitor::initialize()
{
    // create config dir if it doesnt exist
    if (!SD.exists(PATH_CONFIG_DIR) || !SD.exists(PATH_HISTORY_DIR))
    {
        SD.mkdir(PATH_CONFIG_DIR);
        SD.mkdir(PATH_HISTORY_DIR);
    }

    // scan for node config files
    File configDir = SD.open(PATH_CONFIG_DIR);
    File file = configDir.openNextFile();
    uint32_t node;
    while (file)
    {
        if (sscanf(file.name(), "%08x_config", &node))
        {
            Serial.printf("Config for %08x: ", node);

            struct NodeConfig config;
            file.read((uint8_t *)&config, sizeof(NodeConfig));

            struct Node data;
            data.calibration = config.calibration;
            data.threshold = config.threshold;

            // initializeNodeHistory(node, &data);

            nodes[node] = data;

            Serial.printf("Calibration: %.2f, Threshold: %.2f\n", config.calibration, config.threshold);
        }

        file.close();
        file = configDir.openNextFile();
    }

    // open settings file and create it if it doesnt exist
    File settingsFile = SD.open(PATH_SETTINGS, FILE_READ);
    if (!settingsFile)
    {
        settingsFile.close();
        settingsFile = SD.open(PATH_SETTINGS, FILE_WRITE, true);
        memset(&settings, 0, sizeof(Settings));
        settingsFile.write((uint8_t *)&settings, sizeof(Settings));
    }

    // load settings
    settingsFile.read((uint8_t *)&settings, sizeof(Settings));
    settingsFile.close();

    // set wifi if ssid is set
    if (strlen(settings.ssid))
    {
        initializeWiFi(settings.ssid, settings.password);
    }
}

void FloodMonitor::initializeLoRa(int cs, int reset, int dio, int freqMhz)
{
    layer1 = new Layer1Class();
    layer1->setPins(cs, reset, dio);
    layer1->setLoRaFrequency(freqMhz * 1E6);
    // layer1->setTxPower(30);
    if (layer1->init())
    {
        layer2 = new LL2Class(layer1);
        layer2->setLocalAddress(nodeAddress);
        layer2->init();
    }
}

void FloodMonitor::initializeAP()
{
    // initialize wifi as access point first
    char ssid[32];
    sprintf(ssid, "bfast-hub %s", nodeAddress);
    WiFi.softAP(ssid);

    Serial.printf("AP Address: %s\n", WiFi.softAPIP().toString());
}

void FloodMonitor::initializeWiFi(char *ssid, char *password)
{
    WiFi.mode(WIFI_STA);

    Serial.printf("Scanning for %s", ssid);
    display->displayWiFi(-1, ssid, "");
    int discovered = 0;
    int retries = 3;
    while (!discovered && retries)
    {
        Serial.print(".");
        discovered = WiFi.scanNetworks(false, false, false, 300, 0, ssid);
        retries--;
    }

    if (!discovered)
    {
        Serial.println("\nFailed to find network");
        display->displayWiFi(0, ssid, "");
        delay(3000);
        display->clear();
        initializeAP();
        return;
    }

    Serial.println("\nFound network");

    Serial.print("Connecting");
    WiFi.begin(ssid, password);
    retries = 20;
    while (WiFi.status() != WL_CONNECTED && retries)
    {
        Serial.print(".");
        retries--;
        delay(1000);
    }

    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("\nFailed to connect to network");
        display->displayWiFi(0, ssid, "");
        delay(3000);
        display->clear();
        initializeAP();
        return;
    }

    Serial.println("\nConnected");

    Serial.printf("IP Address: ");
    Serial.println(WiFi.localIP());

    display->displayWiFi(1, ssid, WiFi.localIP().toString().c_str());
    delay(3000);

    setenv("TZ", "GMT-8", 1);
    tzset();

    // synchronize time
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();

    Serial.print("Waiting for time sync");
    display->displayTime(-1);
    retries = 5;
    while (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED && retries)
    {
        Serial.print(".");
        delay(1000);
        retries--;
    }
    Serial.println();
    Serial.printf("SNTP status: %d\n", esp_sntp_get_sync_status());
    Serial.println("Time synced");

    display->displayTime(1);
    delay(3000);
    display->clear();

    printTime();

    strcpy(settings.ssid, ssid);
    strcpy(settings.password, password);

    saveSettings();
}

void FloodMonitor::connectDisplay(DisplayService *displayService)
{
    display = displayService;
}

void FloodMonitor::connectWebSocket(AsyncWebSocket *ws)
{
    webSocket = ws;
}

void FloodMonitor::sendConfig()
{
    struct SettingsData data;
    data.settings = settings;
    webSocket->binaryAll((uint8_t *)&data, sizeof(SettingsData));
}

void FloodMonitor::updateNodes()
{
    if (millis() - lastNodesUpdate < 5000)
        return;

    // Serial.printf("Last nodes update: %ds ago\n", millis() - lastNodesUpdate);

    lastNodesUpdate = millis();

    Serial.println("Updating nodes");

    struct NodeStatusData status;
    status.count = 0;

    int i = 0;
    for (const std::pair<uint32_t, Node> &n : nodes)
    {
        status.count++;
        struct NodeData *nodeData = &(status.nodes[i++]);
        nodeData->node = n.first;
        nodeData->calibration = n.second.calibration;
        nodeData->threshold = n.second.threshold;
        uint64_t elapsed = lastNodesUpdate - n.second.lastUpdate;
        nodeData->online = elapsed < 30000;

        // sendNodeData(n.first, (Node *)&n.second);
    }

    File file = SD.open("/statuses.bin", FILE_WRITE, true);
    file.write((uint8_t*)&status, sizeof(NodeStatusData));
    file.close();

    webSocket->binaryAll((uint8_t *)&status, sizeof(NodeStatusData));
}

void FloodMonitor::calibrateNode(uint32_t node, float calibration)
{
    nodes[node].calibration = calibration;
    saveNodeConfig(node);
    Serial.printf("Calibrated node %08x: %.2f\n", node, calibration);
}

void FloodMonitor::setNodeThreshold(uint32_t node, float threshold)
{
    nodes[node].threshold = threshold;
    saveNodeConfig(node);
    Serial.printf("Set threshold for node %08x: %.2f\n", node, threshold);
}

File *FloodMonitor::getNodeHistory(uint32_t node)
{
    return &nodes[node].history;
}

void FloodMonitor::loop()
{
    layer2->daemon();

    struct Packet packet = layer2->readData();
    if (packet.datagram.type == 0xf1) // flood data
    {
        uint32_t node = packet.sender[0] << 24 | packet.sender[1] << 16 | packet.sender[2] << 8 | packet.sender[3];
        struct SensorData *sensorData = (SensorData *)&packet.datagram.message;
        if (nodes.find(node) == nodes.end())
            saveNodeConfig(node);
        struct Node nodeData = nodes[node];
        initializeNodeHistory(node, &nodes[node]);

        Serial.printf("%08x: ", node);

        time_t now;
        time(&now);

        struct FloodData floodData;
        floodData.node = node;
        floodData.waterLevel = sensorData->waterLevel;
        floodData.waterLevelCalibrated = sensorData->waterLevel;
        floodData.rain = sensorData->rain;
        floodData.time = now;

        if (nodeData.calibration > 0)
        {
            floodData.waterLevelCalibrated = nodeData.calibration - sensorData->waterLevel;

            if (floodData.waterLevelCalibrated >= nodeData.threshold)
            {
                sendAlert(node, floodData.waterLevel, floodData.waterLevelCalibrated);
                Serial.println("Water level above threshold!");
            }
        }

        (&nodes[node])->lastUpdate = millis();

        Serial.printf("Level: %.2f (%.2f), Rain: %d, Time: %llu\n",
                      floodData.waterLevelCalibrated,
                      floodData.waterLevel,
                      floodData.rain,
                      floodData.time);

        writeNodeHistory(node, &nodeData, &floodData);

        webSocket->binaryAll((const uint8_t *)&floodData, sizeof(FloodData));
    }

    updateNodes();
}

void FloodMonitor::writeNodeHistory(uint32_t node, Node *nodeData, FloodData *floodData)
{
    Serial.printf("Writing history for node %08x\n", node);

    char historyNameBuffer[64];
    sprintf(historyNameBuffer, "%s/%08x_history.csv", PATH_HISTORY_DIR, node);
    File file = SD.open(historyNameBuffer, FILE_APPEND, true);

    char historyLineBuffer[64];
    int printed = sprintf(historyLineBuffer, "%08x,%llu,%.4f,%.4f,%.4f,%04d,%.4f\n",
                          floodData->node,
                          floodData->time,
                          floodData->waterLevel,
                          nodeData->calibration,
                          floodData->waterLevelCalibrated,
                          floodData->rain,
                          nodeData->threshold);
    // Serial.printf("%08x,%llu,%.4f,%.4f,%.4f,%04d,%.4f\n",
    //               floodData->node,
    //               floodData->time,
    //               floodData->waterLevel,
    //               nodeData->calibration,
    //               floodData->waterLevelCalibrated,
    //               floodData->rain,
    //               nodeData->threshold);
    file.write((uint8_t *)historyLineBuffer, printed);
    file.close();
}

void FloodMonitor::initializeNodeHistory(uint32_t node, Node *data)
{
    if (!data->history)
    {
        Serial.printf("Loading history for node %08x\n", node);

        char historyNameBuffer[64];
        sprintf(historyNameBuffer, "%s/%08x_history.csv", PATH_HISTORY_DIR, node);
        data->history = SD.open(historyNameBuffer, FILE_APPEND, true);
    }
}

void FloodMonitor::saveSettings()
{
    File settingsFile = SD.open(PATH_SETTINGS, FILE_WRITE, true);
    if (settingsFile)
    {
        settingsFile.write((uint8_t *)&settings, sizeof(Settings));
        settingsFile.close();
    }
}

void FloodMonitor::saveNodeConfig(uint32_t node)
{
    char path[64];
    sprintf(path, "%s/%08x_config", PATH_CONFIG_DIR, node);
    File file = SD.open(path, FILE_WRITE, true);

    struct NodeConfig config;
    config.calibration = nodes[node].calibration;
    config.threshold = nodes[node].threshold;

    file.write((uint8_t *)&config, sizeof(NodeConfig));
    file.close();
}

void FloodMonitor::sendNodeData(uint32_t node, Node *data)
{
    struct NodeData nodeData;

    nodeData.node = node;
    nodeData.calibration = data->calibration;
    nodeData.threshold = data->threshold;
    uint64_t elapsed = millis() - data->lastUpdate;
    nodeData.online = elapsed < 30000;

    Serial.printf("Updated node %08x\n", node);

    // Serial.printf("Elapsed: %llu\n", elapsed);
    // Serial.printf("%08x last update %lus ago (%lu - %lu)\n", node, elapsed, millis(), data->lastUpdate);

    webSocket->binaryAll((uint8_t *)&nodeData, sizeof(NodeData));
}

void FloodMonitor::sendAlert(uint32_t node, float waterLevel, float waterLevelCalibrated)
{
    struct AlertData alertData;

    alertData.node = node;
    alertData.waterLevel = waterLevel;
    alertData.waterLevelCalibrated = waterLevelCalibrated;
    webSocket->binaryAll((const uint8_t *)&alertData, sizeof(AlertData));
}