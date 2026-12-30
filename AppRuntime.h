
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <ArduinoJson.h>

// =====================================================
// UNIVERSAL ESP32 APP RUNTIME
// Reads apps from catalog.json.
// Apps are defined by manifest.json and ui.json.
// =====================================================

template <typename DisplayType>
class AppRuntime {
public:

    using ActionCallback =
        void (*)(const String& appId, const String& action);

    AppRuntime(DisplayType& display, fs::FS& filesystem)
        : _display(display), _fs(filesystem) {
    }

    // -------------------------------------------------
    // INITIALIZE
    // -------------------------------------------------

    bool begin(const char* catalogPath = "/catalog.json") {

        _catalogPath = catalogPath;

        if (!_fs.exists(_catalogPath)) {
            Serial.println("APP RUNTIME: catalog.json missing");
            return false;
        }

        JsonDocument doc;

        File file = _fs.open(_catalogPath, FILE_READ);

        if (!file) {
            Serial.println("APP RUNTIME: cannot open catalog");
            return false;
        }

        DeserializationError error = deserializeJson(doc, file);
        file.close();

        if (error) {
            Serial.println("APP RUNTIME: invalid catalog JSON");
            return false;
        }

        JsonArray apps = doc["apps"].as<JsonArray>();

        _appCount = apps.size();

        Serial.print("APP RUNTIME: ");
        Serial.print(_appCount);
        Serial.println(" apps found");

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

        File catalogFile = _fs.open(_catalogPath, FILE_READ);

        if (!catalogFile) return false;

        DeserializationError error =
            deserializeJson(catalog, catalogFile);

        catalogFile.close();

        if (error) return false;

        JsonArray apps = catalog["apps"].as<JsonArray>();

        String manifestPath = "";

        for (JsonObject app : apps) {

            if (app["id"].as<String>() == appId) {
                manifestPath = app["manifest"].as<String>();
                break;
            }
        }

        if (manifestPath.length() == 0) {
            Serial.println("APP RUNTIME: app not found");
            return false;
        }

        if (!_fs.exists("/" + manifestPath)) {
            Serial.println("APP RUNTIME: manifest missing");
            return false;
        }

        JsonDocument manifest;

        File manifestFile = _fs.open(
            "/" + manifestPath, FILE_READ
        );

        if (!manifestFile) return false;

        error = deserializeJson(manifest, manifestFile);
        manifestFile.close();

        if (error) return false;

        if (manifest["id"].as<String>() != appId) {
            Serial.println("APP RUNTIME: manifest ID mismatch");
            return false;
        }

        String appFolder = manifestPath.substring(
            0, manifestPath.lastIndexOf('/')
        );

        _uiPath = "/" + appFolder + "/ui.json";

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
    // DRAW APP INTERFACE
    // -------------------------------------------------

    void draw() {

        if (!_running) return;

        JsonDocument ui;

        File file = _fs.open(_uiPath, FILE_READ);

        if (!file) return;

        DeserializationError error = deserializeJson(ui, file);
        file.close();

        if (error) {
            Serial.println("APP RUNTIME: invalid UI JSON");
            return;
        }

        JsonObject screen = ui["screen"];

        _display.fillScreen(0x0000);

        // Screen title
        String title = screen["title"] | _currentAppId;

        _display.setTextColor(0xFFFF, 0x0000);
        _display.setTextSize(2);
        _display.drawString(title, 10, 10);

        // Draw controls
        JsonArray controls = ui["controls"].as<JsonArray>();

        int buttonY = 55;

        for (JsonObject control : controls) {

            String type = control["type"] | "";
            String label = control["label"] | "";
            String id = control["id"] | "";

            if (type != "button") continue;

            int x = control["x"] | 10;
            int y = control["y"] | buttonY;
            int w = control["width"] | 140;
            int h = control["height"] | 35;

            _display.drawRect(x, y, w, h, 0xFFFF);

            _display.setTextSize(1);
            _display.drawCentreString(
                label,
                x + w / 2,
                y + h / 2,
                1
            );

            buttonY += h + 8;
        }
    }

    // -------------------------------------------------
    // TOUCH HANDLER
    // -------------------------------------------------

    bool touch(int x, int y) {

        if (!_running) return false;

        JsonDocument ui;

        File file = _fs.open(_uiPath, FILE_READ);

        if (!file) return false;

        DeserializationError error = deserializeJson(ui, file);
        file.close();

        if (error) return false;

        JsonArray controls = ui["controls"].as<JsonArray>();

        int buttonY = 55;

        for (JsonObject control : controls) {

            String type = control["type"] | "";

            if (type != "button") continue;

            String action = control["action"] | "";

            int bx = control["x"] | 10;
            int by = control["y"] | buttonY;
            int bw = control["width"] | 140;
            int bh = control["height"] | 35;

            if (x >= bx && x <= bx + bw &&
                y >= by && y <= by + bh) {

                if (action == "return_home") {
                    close();
                    return true;
                }

                if (_actionCallback && action.length()) {
                    _actionCallback(_currentAppId, action);
                }

                return true;
            }

            buttonY += bh + 8;
        }

        return false;
    }

    // -------------------------------------------------
    // ACTION CALLBACK
    // -------------------------------------------------

    void setActionCallback(ActionCallback callback) {
        _actionCallback = callback;
    }

    // -------------------------------------------------
    // CLOSE APP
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
};
