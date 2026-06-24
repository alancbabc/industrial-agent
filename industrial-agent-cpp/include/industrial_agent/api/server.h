#pragma once

#include "schemas/types.h"

namespace industrial_agent {

class ApiServer {
public:
    ApiServer(const String& host, int port);
    ~ApiServer();

    void start();
    void stop();

private:
    struct Impl;
    Impl* pImpl_;
};

}
