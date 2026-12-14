#pragma once
#include "Arduino.h"
struct SPIClass { void setRX(int) {} void setSCK(int) {} void setTX(int) {} };
extern SPIClass SPI;
