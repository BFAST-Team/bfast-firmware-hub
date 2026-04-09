#include "DisplayService.h"

DisplayService::DisplayService(SSD1306Wire *oledDisplay)
{
    display = oledDisplay;
    width = display->getWidth();
    height = display->getHeight();
}

void DisplayService::clear()
{
    display->clear();
    display->display();
}

void DisplayService::displayNoSD()
{
    display->clear();

    int size = 16;
    int radius = size / 2;
    int offset = radius / 2;
    int center = width / 2;
    int x = center - radius;
    int y = 0;
    display->drawCircle(x + radius, y + radius, radius);
    display->drawLine(offset + x, offset + y, offset + x + radius, offset + y + radius);
    display->drawLine(offset + x + radius, offset + y, offset + x, offset + y + radius);

    display->setFont(ArialMT_Plain_10);

    int lineY = size + 2;
    displayTextCenter(lineY, "No SD Card Detected");
    display->drawHorizontalLine(0, lineY + 12, width);
    lineY += 10 + 4;
    displayTextCenter(lineY, "Please insert an SD card");
    lineY += 10;
    displayTextCenter(lineY, "and restart the device for");
    lineY += 10;
    displayTextCenter(lineY, "full functionality.");

    // display->drawString(0, 0, "No SD card\nfound");
    display->display();
}

void DisplayService::displayWiFi(int state, char *ssid, const char *ip)
{
    display->clear();

    int size = 16;
    int radius = size / 2;
    int offset = radius / 2;
    int center = width / 2;
    int x = center - radius;
    int y = 0;
    display->drawCircle(x + radius, y + radius, radius);

    if (state == -1)
    {
        display->drawHorizontalLine(center, radius, 1);
        display->drawHorizontalLine(center - 4, radius, 1);
        display->drawHorizontalLine(center + 4, radius, 1);
    }
    else if (state == 0)
    {
        display->drawLine(offset + x, offset + y, offset + x + radius, offset + y + radius);
        display->drawLine(offset + x + radius, offset + y, offset + x, offset + y + radius);
    }
    else if (state == 1)
    {
        // display->drawVerticalLine(center, 4, 1);
        // display->drawVerticalLine(center, 8, 6);

        display->drawLine(x + 4, 8, x + 6, 12);
        display->drawLine(x + 6, 12, x + 12, 4);
    }

    display->setFont(ArialMT_Plain_10);
    int lineY = size + 2;

    if (state == -1)
    {
        displayTextCenter(lineY, "Connecting");
    }
    else if (state == 0)
    {
        displayTextCenter(lineY, "Failed to Connect");
    }
    else if (state == 1)
    {
        displayTextCenter(lineY, "Connected");
    }

    display->drawHorizontalLine(0, lineY + 12, width);
    lineY += 10 + 4;
    lineY += 10;
    displayTextCenter(lineY, ssid);
    lineY += 10;
    if (state == 1) displayTextCenter(lineY, ip);

    // display->drawString(0, 0, "No SD card\nfound");
    display->display();
}

void DisplayService::displayTime(int state)
{
    display->clear();

    int size = 16;
    int radius = size / 2;
    int offset = radius / 2;
    int center = width / 2;
    int x = center - radius;
    int y = 0;
    display->drawCircle(x + radius, y + radius, radius);

    if (state == -1)
    {
        display->drawHorizontalLine(center, radius, 1);
        display->drawHorizontalLine(center - 4, radius, 1);
        display->drawHorizontalLine(center + 4, radius, 1);
    }
    else if (state == 0)
    {
        display->drawLine(offset + x, offset + y, offset + x + radius, offset + y + radius);
        display->drawLine(offset + x + radius, offset + y, offset + x, offset + y + radius);
    }
    else if (state == 1)
    {
        display->drawHorizontalLine(center, radius, 6);
        display->drawVerticalLine(center, 2, 6);
    }

    display->setFont(ArialMT_Plain_10);
    int lineY = size + 2;

    if (state == -1)
    {
        displayTextCenter(lineY, "Syncing Time");
    }
    else if (state == 0)
    {
        displayTextCenter(lineY, "Failed to Sync Time");
    }
    else if (state == 1)
    {
        displayTextCenter(lineY, "Time Synced");
    }

    // display->drawHorizontalLine(0, lineY + 12, width);
    // lineY += 10 + 4;
    // displayTextCenter(lineY, "Please insert an SD card");
    // lineY += 10;
    // displayTextCenter(lineY, "and restart the device for");
    // lineY += 10;
    // displayTextCenter(lineY, "full functionality.");

    // display->drawString(0, 0, "No SD card\nfound");
    display->display();
    return;
}

void DisplayService::dumpBuffer(const char *fileName)
{
    File ex = SD.open("/screenshot.bin", FILE_WRITE, true);
    ex.write(display->buffer, width * height / 8);
    ex.close(); 
}

void DisplayService::update(std::set<uint32_t> nodes)
{
    display->clear();
    uint8_t *nodePointer;
    int currentY = 0;
    for (uint32_t node : nodes)
    {
        memset(stringBuffer, 0, 256);
        nodePointer = (uint8_t *)&node;
        // Serial.printf("%02x%02x%02x%02x");
        display->drawStringf(0, currentY, stringBuffer, "%02x%02x%02x%02x", nodePointer[0], nodePointer[1], nodePointer[2], nodePointer[3]);
        currentY += 13;
    }
    display->display();
}

void DisplayService::displayTextCenter(int y, const char *text)
{
    int stringWidth = display->getStringWidth(text);
    display->drawString(width / 2 - stringWidth / 2, y, text);
}

// void DisplayService::displayData(FloodData data)
// {
//     sprintf(stringBuffer, "Level: %.2f, Rain: %d", data.waterLevel, data.rain);
//     lines.push_back(stringBuffer);

//     while (lines.size() > maxLines)
//     {
//         lines.pop_front();
//     }

//     int l = 0;
//     display->clear();
//     for (String line : lines)
//     {
//         display->drawString(0, l * 13, line);
//         l++;
//     }
//     display->display();
// }