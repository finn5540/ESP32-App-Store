
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <ArduinoJson.h>

// =====================================================
// UNIVERSAL ESP32 APP RUNTIME
// Display: LovyanGFX-compatible
// JSON: ArduinoJson 7
// =====================================================

template <typename DisplayType>
class AppRuntime {
public:

    using ActionCallback =
        void (*)(const String&, const String&);

    AppRuntime(DisplayType& display, fs::FS& filesystem)
        : _display(display), _fs(filesystem) {}

    // -------------------------------------------------
    // INITIALIZE
    // -------------------------------------------------

    bool begin(const char* catalog = "/catalog.json") {

        _catalogPath = catalog;

        if (!_fs.exists(_catalogPath)) {
            Serial.println("Runtime: catalog missing");
            return false;
        }

        JsonDocument doc;

        File file = _fs.open(_catalogPath, FILE_READ);
        if (!file) return false;

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) {
            Serial.println("Runtime: invalid catalog");
            return false;
        }

        JsonArray apps = doc["apps"].as<JsonArray>();

        _appCount = apps.size();

        Serial.printf("Runtime: %d apps found\n", _appCount);

        return true;
    }

    // -------------------------------------------------
    // APP INFORMATION
    // -------------------------------------------------

    int getAppCount() const {
        return _appCount;
    }

    String getAppId(int index) {
        JsonDocument doc;

        File file = _fs.open(_catalogPath, FILE_READ);
        if (!file) return "";

        if (deserializeJson(doc, file)) {
            file.close();
            return "";
        }

        file.close();

        JsonArray apps = doc["apps"].as<JsonArray>();

        if (index < 0 || index >= (int)apps.size()) {
            return "";
        }

        return apps[index]["id"].as<String>();
    }

    String getAppName(int index) {
        JsonDocument doc;

        File file = _fs.open(_catalogPath, FILE_READ);
        if (!file) return "";

        if (deserializeJson(doc, file)) {
            file.close();
            return "";
        }

        file.close();

        JsonArray apps = doc["apps"].as<JsonArray>();

        if (index < 0 || index >= (int)apps.size()) {
            return "";
        }

        return apps[index]["name"].as<String>();
    }

    // -------------------------------------------------
    // LAUNCH APP
    // -------------------------------------------------

    bool launch(const String& appId) {

        close();

        JsonDocument catalog;

        File file = _fs.open(_catalogPath, FILE_READ);
        if (!file) return false;

        DeserializationError error =
            deserializeJson(catalog, file);

        file.close();

        if (error) return false;

        JsonArray apps = catalog["apps"].as<JsonArray>();

        String manifestPath;

        for (JsonObject app : apps) {
            if (app["id"].as<String>() == appId) {
                manifestPath = app["manifest"].as<String>();
                break;
            }
        }

        if (!manifestPath.length()) return false;

        if (!manifestPath.startsWith("/")) {
            manifestPath = "/" + manifestPath;
        }

        JsonDocument manifest;

        file = _fs.open(manifestPath, FILE_READ);
        if (!file) return false;

        error = deserializeJson(manifest, file);
        file.close();

        if (error) return false;

        if (manifest["id"].as<String>() != appId) {
            return false;
        }

        String folder = manifestPath.substring(
            0, manifestPath.lastIndexOf('/')
        );

        _uiPath = folder + "/ui.json";

        if (!_fs.exists(_uiPath)) return false;

        _currentAppId = appId;
        _running = true;

        draw();

        return true;
    }

    // -------------------------------------------------
    // DRAW INTERFACE
    // -------------------------------------------------

    void draw() {

        if (!_running) return;

        JsonDocument doc;

        File file = _fs.open(_uiPath, FILE_READ);
        if (!file) return;

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) return;

        JsonObject screen = doc["screen"];

        _display.fillScreen(0x0000);

        String title = screen["title"] | _currentAppId;

        _display.setTextColor(0xFFFF, 0x0000);
        _display.setTextSize(2);
        _display.drawString(title, 10, 10);

        JsonArray elements = doc["elements"].as<JsonArray>();

        for (JsonObject element : elements) {
            drawElement(element);
        }
    }

    // -------------------------------------------------
    // ELEMENT RENDERER
    // -------------------------------------------------

    void drawElement(JsonObject element) {

        String type = element["type"] | "";

        int x = element["x"] | 10;
        int y = element["y"] | 50;
        int w = element["width"] | 100;
        int h = element["height"] | 35;

        if (type == "label") {

            String text = element["text"] | "";

            uint16_t color = element["color"] | 0xFFFF;

            _display.setTextColor(color, 0x0000);
            _display.setTextSize(element["size"] | 1);
            _display.drawString(text, x, y);
        }

        else if (type == "button") {

            String text = element["text"] | "Button";

            _display.drawRect(x, y, w, h, 0xFFFF);

            _display.setTextColor(0xFFFF, 0x0000);
            _display.setTextSize(1);

            _display.drawCentreString(
                text,
                x + w / 2,
                y + h / 2 - 4,
                1
            );
        }

        else if (type == "image") {

            String path = element["source"] | "";

            if (path.length()) {
                if (!path.startsWith("/")) {
                    path = "/" + path;
                }

                if (_fs.exists(path)) {
                    _display.drawBmpFile(
                        _fs,
                        path.c_str(),
                        x,
                        y
                    );
                }
            }
        }

        else if (type == "image_grid") {

            String directory = element["source"] | "/FILES/";

            int columns = element["columns"] | 3;
            int cellWidth = element["cell_width"] | 90;
            int cellHeight = element["cell_height"] | 65;

            drawImageGrid(
                directory,
                x,
                y,
                columns,
                cellWidth,
                cellHeight
            );
        }
    }

    // -------------------------------------------------
    // IMAGE GRID
    // -------------------------------------------------

    void drawImageGrid(
        const String& directory,
        int startX,
        int startY,
        int columns,
        int cellWidth,
        int cellHeight
    ) {

        File dir = _fs.open(directory);

        if (!dir || !dir.isDirectory()) {
            if (dir) dir.close();
            return;
        }

        int index = 0;

        File entry = dir.openNextFile();

        while (entry) {

            String name = entry.name();
            String upper = name;
            upper.toUpperCase();

            bool isBmp = upper.endsWith(".BMP");

            if (!entry.isDirectory() && isBmp) {

                int col = index % columns;
                int row = index / columns;

                int x = startX + col * cellWidth;
                int y = startY + row * cellHeight;

                String path = name;

                if (!path.startsWith("/")) {
                    path = directory + path;
                }

                _display.drawBmpFile(
                    _fs,
                    path.c_str(),
                    x,
                    y
                );

                index++;
            }

            entry.close();
            entry = dir.openNextFile();
        }

        dir.close();
    }

    // -------------------------------------------------
    // TOUCH
    // -------------------------------------------------

    bool touch(int x, int y) {

        if (!_running) return false;

        JsonDocument doc;

        File file = _fs.open(_uiPath, FILE_READ);
        if (!file) return false;

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) return false;

        JsonArray elements = doc["elements"].as<JsonArray>();

        for (JsonObject element : elements) {

            String type = element["type"] | "";

            if (type != "button") continue;

            int bx = element["x"] | 10;
            int by = element["y"] | 50;
            int bw = element["width"] | 100;
            int bh = element["height"] | 35;

            if (x >= bx && x <= bx + bw &&
                y >= by && y <= by + bh) {

                String action = element["action"] | "";

                if (action == "return_home") {
                    close();
                    return true;
                }

                if (_callback && action.length()) {
                    _callback(_currentAppId, action);
                }

                return true;
            }
        }

        return false;
    }

    // -------------------------------------------------
    // CALLBACK
    // -------------------------------------------------

    void setActionCallback(ActionCallback callback) {
        _callback = callback;
    }

    // -------------------------------------------------
    // CLOSE
    // -------------------------------------------------

    void close() {
        _running = false;
        _currentAppId = "";
        _uiPath = "";
    }

    bool isRunning() const {
        return _running;
    }

    String getCurrentAppId() const {
        return _currentAppId;
    }

private:

    DisplayType& _display;
    fs::FS& _fs;

    String _catalogPath = "/catalog.json";
    String _uiPath = "";
    String _currentAppId = "";

    int _appCount = 0;

    bool _running = false;

    ActionCallback _callback = nullptr;
};
