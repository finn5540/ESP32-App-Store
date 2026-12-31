
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <ArduinoJson.h>

// =====================================================
// UNIVERSAL ESP32 APP RUNTIME
// Compatible with LovyanGFX-style displays.
// Requires ArduinoJson 7.
// =====================================================

template <typename DisplayType>
class AppRuntime {
public:

    using ActionCallback =
        void (*)(const String&, const String&);

    using ImageCallback =
        bool (*)(const char*, int, int, int, int);

    AppRuntime(DisplayType& display, fs::FS& filesystem)
        : _display(display), _fs(filesystem) {}

    // -------------------------------------------------
    // INITIALIZE
    // -------------------------------------------------

    bool begin(const char* catalogPath = "/catalog.json") {

        _catalogPath = catalogPath;

        if (!_fs.exists(_catalogPath)) {
            Serial.println("APP RUNTIME: catalog missing");
            return false;
        }

        JsonDocument doc;

        File file = _fs.open(_catalogPath, FILE_READ);
        if (!file) return false;

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) {
            Serial.println("APP RUNTIME: catalog JSON error");
            return false;
        }

        JsonArray apps = doc["apps"].as<JsonArray>();

        if (apps.isNull()) return false;

        _appCount = apps.size();

        Serial.printf(
            "APP RUNTIME: %d apps available\n",
            _appCount
        );

        return true;
    }

    // -------------------------------------------------
    // CALLBACKS
    // -------------------------------------------------

    void setActionCallback(ActionCallback callback) {
        _actionCallback = callback;
    }

    void setImageCallback(ImageCallback callback) {
        _imageCallback = callback;
    }

    // -------------------------------------------------
    // APP INFORMATION
    // -------------------------------------------------

    int getAppCount() const {
        return _appCount;
    }

    String getAppId(int index) {
        return getCatalogValue(index, "id");
    }

    String getAppName(int index) {
        return getCatalogValue(index, "name");
    }

    String getCatalogValue(int index, const char* key) {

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

        return apps[index][key] | "";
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

            if (String(app["id"] | "") == appId) {
                manifestPath = app["manifest"] | "";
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

        if (String(manifest["id"] | "") != appId) {
            return false;
        }

        int slash = manifestPath.lastIndexOf('/');

        if (slash < 0) return false;

        String folder = manifestPath.substring(0, slash);

        _uiPath = folder + "/ui.json";

        if (!_fs.exists(_uiPath)) {
            Serial.println("APP RUNTIME: ui.json missing");
            return false;
        }

        _currentAppId = appId;
        _running = true;

        draw();

        Serial.print("APP RUNTIME: launched ");
        Serial.println(appId);

        return true;
    }

    // -------------------------------------------------
    // DRAW SCREEN
    // -------------------------------------------------

    void draw() {

        if (!_running) return;

        JsonDocument doc;

        File file = _fs.open(_uiPath, FILE_READ);
        if (!file) return;

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) {
            Serial.println("APP RUNTIME: UI JSON error");
            return;
        }

        JsonObject screen = doc["screen"];

        _display.fillScreen(0x0000);

        String title = screen["title"] | _currentAppId;

        _display.setTextColor(0xFFFF, 0x0000);
        _display.setTextSize(2);
        _display.drawString(title, 8, 5);

        JsonArray elements = doc["elements"].as<JsonArray>();

        for (JsonObject element : elements) {
            drawElement(element);
        }
    }

    // -------------------------------------------------
    // UNIVERSAL ELEMENT RENDERER
    // -------------------------------------------------

    void drawElement(JsonObject element) {

        String type = element["type"] | "";

        int x = element["x"] | 5;
        int y = element["y"] | 40;
        int w = element["width"] | 100;
        int h = element["height"] | 35;

        if (type == "label") {

            String value = element["text"] | "";

            uint16_t color = element["color"] | 0xFFFF;

            int size = element["size"] | 1;

            _display.setTextColor(color, 0x0000);
            _display.setTextSize(size);
            _display.drawString(value, x, y);
        }

        else if (type == "button") {

            String value = element["text"] | "Button";

            _display.drawRoundRect(
                x, y, w, h, 4, 0xFFFF
            );

            _display.setTextColor(0xFFFF, 0x0000);
            _display.setTextSize(1);

            _display.drawCentreString(
                value,
                x + w / 2,
                y + h / 2 - 4
            );
        }

        else if (type == "image") {

            String path = element["source"] | "";

            if (path.length() && _imageCallback) {

                if (!path.startsWith("/")) {
                    path = "/" + path;
                }

                _imageCallback(
                    path.c_str(), x, y, w, h
                );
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

        if (!_imageCallback || columns <= 0) return;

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

            bool supported = upper.endsWith(".BMP");

            if (!entry.isDirectory() && supported) {

                int col = index % columns;
                int row = index / columns;

                int x = startX + col * cellWidth;
                int y = startY + row * cellHeight;

                String path = name;

                if (!path.startsWith("/")) {
                    path = directory + path;
                }

                _imageCallback(
                    path.c_str(),
                    x,
                    y,
                    cellWidth,
                    cellHeight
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

            int bx = element["x"] | 5;
            int by = element["y"] | 40;
            int bw = element["width"] | 100;
            int bh = element["height"] | 35;

            if (x >= bx && x <= bx + bw &&
                y >= by && y <= by + bh) {

                String action = element["action"] | "";

                if (action == "return_home") {
                    close();
                    return true;
                }

                if (_actionCallback && action.length()) {
                    _actionCallback(
                        _currentAppId,
                        action
                    );
                }

                return true;
            }
        }

        return false;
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

    ActionCallback _actionCallback = nullptr;
    ImageCallback _imageCallback = nullptr;
};
