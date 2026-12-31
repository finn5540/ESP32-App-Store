#pragma once

#include <Arduino.h>
#include "AppRuntime.h"

template <typename DisplayType>
class AppStore {
public:
  AppStore(DisplayType& display, AppRuntime<DisplayType>& runtime)
    : _display(display), _runtime(runtime) {}

  void draw() {
    _display.fillScreen(TFT_BLACK);
    _display.setTextColor(TFT_WHITE, TFT_BLACK);
    _display.setTextSize(2);
    _display.drawCentreString("APP STORE", 160, 10);

    _display.setTextSize(1);

    int count = _runtime.getAppCount();

    if (count == 0) {
      _display.drawCentreString("No apps available", 160, 105);
    }

    for (int i = 0; i < count; i++) {
      int y = 42 + i * 48;

      _display.drawRoundRect(12, y, 296, 40, 6, TFT_WHITE);
      _display.drawString(_runtime.getAppName(i), 24, y + 13);
      _display.drawRightString("OPEN", 292, y + 13);
    }

    drawNavigation();
  }

  bool touch(int x, int y) {
    if (y >= 216) {
      if (x < 106) {
        draw();
      } else {
        return false;
      }
      return true;
    }

    int count = _runtime.getAppCount();

    for (int i = 0; i < count; i++) {
      int rowY = 42 + i * 48;

      if (y >= rowY && y <= rowY + 40) {
        if (_runtime.launch(_runtime.getAppId(i))) {
          return true;
        }

        draw();
        return true;
      }
    }

    return true;
  }

private:
  DisplayType& _display;
  AppRuntime<DisplayType>& _runtime;

  void drawNavigation() {
    _display.drawFastHLine(0, 215, 320, TFT_DARKGREY);
    _display.setTextColor(TFT_WHITE, TFT_BLACK);
    _display.drawCentreString("BACK", 53, 222);
    _display.drawCentreString("HOME", 160, 222);
    _display.drawCentreString("EXIT", 266, 222);
  }
};
