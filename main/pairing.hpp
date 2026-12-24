#pragma once
#include "display.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Dedicated boot mode. The motion loop is never entered during pairing.
[[noreturn]] void pairWifi(QueueHandle_t frames);
