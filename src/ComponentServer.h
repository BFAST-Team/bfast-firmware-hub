#ifndef COMPONENTSERVER_H
#define COMPONENTSERVER_H

#include "Component.h"

#include <LoRaLayer2.h>
#include <list>
#include <set>

class ComponentServer
{
public:
    void connect(Component component);
    void send(Datagram message);
    void updateConnected(std::set<uint32_t> nodes);
};

#endif