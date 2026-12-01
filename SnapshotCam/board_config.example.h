#pragma once
// Only ESP32-S3-EYE: replace all pins with your own vendor's DVP pinout.
constexpr int CAM_D[8] = {11, 9, 8, 10, 12, 18, 17, 16}; // D0-D7 / Y2-Y9
constexpr int CAM_XCLK = 15, CAM_PCLK = 13, CAM_VSYNC = 6, CAM_HREF = 7;
constexpr int CAM_SDA = 4, CAM_SCL = 5, CAM_PWDN = -1, CAM_RESET = -1;
// Optional momentary button between an unused RTC GPIO and GND, external 10k pull-up to 3V3.
constexpr int BUTTON_GPIO = -1;
constexpr unsigned POLL_SECONDS = 300;
