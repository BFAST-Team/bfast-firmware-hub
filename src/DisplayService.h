#ifndef DISPLAYSERVICE_H
#define DISPLAYSERVICE_H

#include <SD.h>

#include <cstdint>
#include <list>
#include <set>

#include <SSD1306Wire.h>

class DisplayService
{
public:
    DisplayService(SSD1306Wire *oledDisplay);

    void clear();

    void displayNoSD();
    void displayWiFi(int state, char* ssid, const char* ip);
    void displayTime(int state);

    void dumpBuffer(const char* fileName);

    void update(std::set<uint32_t> nodes);
    // void displayData(FloodData data);

private:
    const int maxLines = 64 / 13;

    SSD1306Wire *display;
    int width;
    int height;

    char stringBuffer[256];
    std::list<String> lines;

    void displayTextCenter(int y, const char *text);
};

#endif