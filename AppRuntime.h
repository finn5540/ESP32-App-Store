
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <FS.h>
#include "SystemServices.h"

template <typename DisplayType>
class AppRuntime {
public:
  using ActionCallback = bool (*)(const char*, const char*);
  using ImageCallback = bool (*)(const char*, int, int, int, int);

  AppRuntime(DisplayType& display, SystemServices& services)
    : _display(display), _services(services) {}

  bool begin(const char* catalogPath = "/catalog.json") {
    _catalogPath = catalogPath;

    JsonDocument doc;

    if (!loadJson(_catalogPath, doc)) return false;

    JsonArray apps = doc["apps"].as<JsonArray>();
    if (apps.isNull()) return false;

    _appCount = 0;

    for (JsonObject app : apps) {
      if (!app["id"].is<const char*>()) continue;
      if (!app["manifest"].is<const char*>()) continue;
      _appCount++;
    }

    return true;
  }

  int getAppCount() const {
    return _appCount;
  }

  String getAppId(int index) {
    JsonDocument doc;
    if (!loadJson(_catalogPath, doc)) return "";

    JsonArray apps = doc["apps"].as<JsonArray>();

    int found = 0;

    for (JsonObject app : apps) {
      if (!app["id"].is<const char*>()) continue;
      if (!app["manifest"].is<const char*>()) continue;

      if (found == index) return app["id"].as<String>();
      found++;
    }

    return "";
  }

  String getAppName(int index) {
    String id = getAppId(index);
    if (id.length() == 0) return "";

    String manifestPath = findManifest(id);
    if (manifestPath.length() == 0) return "";

    JsonDocument doc;
    if (!loadJson(manifestPath, doc)) return "";

    return doc["name"] | id;
  }

  bool launch(const String& appId) {
    String manifestPath = findManifest(appId);
    if (manifestPath.length() == 0) return false;

    JsonDocument manifest;

    if (!loadJson(manifestPath, manifest)) return false;

    if (manifest["id"].as<String>() != appId) return false;

    String folder = manifestPath.substring(
      0, manifestPath.lastIndexOf('/')
    );

    String appPath = folder + "/app.json";
    String uiPath = folder + "/ui.json";

    JsonDocument appDefinition;
    JsonDocument uiDefinition;

    if (!loadJson(appPath, appDefinition)) return false;
    if (!loadJson(uiPath, uiDefinition)) return false;

    if (appDefinition["id"].as<String>() != appId) return false;

    _currentAppId = appId;
    _currentFolder = folder;
    _uiPath = uiPath;
    _running = true;

    draw();
    return true;
  }

  void draw() {
    if (!_running) return;

    JsonDocument doc;
    if (!loadJson(_uiPath, doc)) {
      showError("UI FILE ERROR");
      return;
    }

    JsonObject screen = doc["screen"].as<JsonObject>();

    _display.fillScreen(TFT_BLACK);
    _display.setTextColor(TFT_WHITE, TFT_BLACK);

    String title = screen["title"] | _currentAppId;

    _display.setTextSize(2);
    _display.drawCentreString(title, 160, 8);

    JsonArray elements = doc["elements"].as<JsonArray>();

    for (JsonObject element : elements) {
      drawElement(element);
    }
  }

  void drawElement(JsonObject element) {
    String type = element["type"] | "";

    int x = element["x"] | 0;
    int y = element["y"] | 0;

    if (type == "label") {
      String value = element["text"] | "";
      int size = element["size"] | 1;
      uint16_t color = element["color"] | TFT_WHITE;

      _display.setTextSize(size);
      _display.setTextColor(color, TFT_BLACK);
      _display.drawString(value, x, y);
    }

    else if (type == "button") {
      String value = element["text"] | "";
      int w = element["width"] | 80;
      int h = element["height"] | 30;

      _display.drawRoundRect(x, y, w, h, 5, TFT_WHITE);
      _display.setTextColor(TFT_WHITE, TFT_BLACK);
      _display.setTextSize(1);
      _display.drawCentreString(value, x + w / 2, y + h / 2 - 4);
    }

    else if (type == "image") {
      String source = element["source"] | "";
      int w = element["width"] | 64;
      int h = element["height"] | 64;

      if (_imageCallback) {
        _imageCallback(source.c_str(), x, y, w, h);
      }
    }

    else if (type == "image_grid") {
      String directory = element["source"] | "/";
      int columns = element["columns"] | 3;
      int cellW = element["cell_width"] | 64;
      int cellH = element["cell_height"] | 64;

      drawImageGrid(directory, x, y, columns, cellW, cellH);
    }
  }

  void drawImageGrid(
    const String& directory,
    int x,
    int y,
    int columns,
    int cellW,
    int cellH
  ) {
    File dir = SD.open(directory);

    if (!dir || !dir.isDirectory()) {
      _display.drawString("Directory unavailable", x, y);
      if (dir) dir.close();
      return;
    }

    int index = 0;

    while (true) {
      File entry = dir.openNextFile();
      if (!entry) break;

      String name = entry.name();
      bool isDirectory = entry.isDirectory();
      entry.close();

      name.toUpperCase();

      bool image =
        name.endsWith(".BMP") ||
        name.endsWith(".JPG") ||
        name.endsWith(".JPEG") ||
        name.endsWith(".PNG");

      if (!isDirectory && image) {
        int col = index % columns;
        int row = index / columns;

        String path = name;

        if (!path.startsWith("/")) {
          path = directory + path;
        }

        if (_imageCallback) {
          _imageCallback(
            path.c_str(),
            x + col * cellW,
            y + row * cellH,
            cellW,
            cellH
          );
        }

        index++;
      }
    }

    dir.close();
  }

  void touch(int x, int y) {
    if (!_running) return;

    JsonDocument doc;
    if (!loadJson(_uiPath, doc)) return;

    JsonArray elements = doc["elements"].as<JsonArray>();

    for (JsonObject element : elements) {
      if ((element["type"] | String("")) != "button") continue;

      int bx = element["x"] | 0;
      int by = element["y"] | 0;
      int bw = element["width"] | 80;
      int bh = element["height"] | 30;

      if (x < bx || x > bx + bw) continue;
      if (y < by || y > by + bh) continue;

      String action = element["action"] | "";

      if (action == "return_home") {
        close();
        return;
      }

      if (_actionCallback) {
        _actionCallback(action.c_str(), _currentAppId.c_str());
      }

      return;
    }
  }

  void close() {
    _running = false;
    _currentAppId = "";
    _currentFolder = "";
    _uiPath = "";
  }

  bool isRunning() const {
    return _running;
  }

  String getCurrentAppId() const {
    return _currentAppId;
  }

  void setActionCallback(ActionCallback callback) {
    _actionCallback = callback;
  }

  void setImageCallback(ImageCallback callback) {
    _imageCallback = callback;
  }

private:
  DisplayType& _display;
  SystemServices& _services;

  String _catalogPath;
  String _currentAppId;
  String _currentFolder;
  String _uiPath;

  int _appCount = 0;
  bool _running = false;

  ActionCallback _actionCallback = nullptr;
  ImageCallback _imageCallback = nullptr;

  bool loadJson(const String& path, JsonDocument& doc) {
    File file = SD.open(path, FILE_READ);
    if (!file) return false;

    DeserializationError error = deserializeJson(doc, file);
    file.close();

    return !error;
  }

  String findManifest(const String& appId) {
    JsonDocument doc;
    if (!loadJson(_catalogPath, doc)) return "";

    JsonArray apps = doc["apps"].as<JsonArray>();

    for (JsonObject app : apps) {
      if (app["id"].as<String>() == appId) {
        return String("/") + app["manifest"].as<String>();
      }
    }

    return "";
  }

  void showError(const char* message) {
    _display.fillScreen(TFT_BLACK);
    _display.setTextColor(TFT_RED, TFT_BLACK);
    _display.setTextSize(1);
    _display.drawCentreString(message, 160, 110);
  }
};
