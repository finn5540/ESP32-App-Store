
#ifndef APP_RUNTIME_H
#define APP_RUNTIME_H

#include <Arduino.h>
#include <FS.h>
#include <ArduinoJson.h>

// =====================================================
// ESP32 APP RUNTIME
// =====================================================

template <typename DisplayType>
class AppRuntime {
public:

  using ImageCallback = void (*)(const String&);
  using WallpaperCallback = void (*)(const String&);

  AppRuntime(
    DisplayType& screen,
    fs::FS& storage
  ) : display(screen), sd(storage) {}

  void setImageCallback(ImageCallback callback) {
    openImageCallback = callback;
  }

  void setWallpaperCallback(WallpaperCallback callback) {
    wallpaperCallback = callback;
  }

  // ---------------------------------------------------
  // LOAD APP STORE CATALOGUE
  // ---------------------------------------------------

  bool begin() {
    if (!sd.exists("/catalog.json")) {
      Serial.println("App catalogue missing");
      return false;
    }

    File file = sd.open("/catalog.json", FILE_READ);

    if (!file) return false;

    JsonDocument doc;

    DeserializationError error = deserializeJson(doc, file);

    file.close();

    if (error) {
      Serial.println("Catalogue JSON error");
      return false;
    }

    JsonArray apps = doc["apps"].as<JsonArray>();

    galleryAvailable = false;

    for (JsonObject app : apps) {
      String id = app["id"] | "";

      if (id == "gallery") {
        galleryAvailable = true;
        galleryManifest = app["manifest"] | "";
        break;
      }
    }

    Serial.println(
      galleryAvailable ?
      "Gallery found in catalogue" :
      "Gallery not found"
    );

    return galleryAvailable;
  }

  // ---------------------------------------------------
  // LAUNCH GALLERY
  // ---------------------------------------------------

  bool launchGallery() {
    if (!galleryAvailable) return false;

    File file = sd.open(
      "/" + galleryManifest,
      FILE_READ
    );

    if (!file) {
      Serial.println("Gallery manifest missing");
      return false;
    }

    JsonDocument manifest;

    DeserializationError error =
      deserializeJson(manifest, file);

    file.close();

    if (error) {
      Serial.println("Gallery manifest error");
      return false;
    }

    if (String(manifest["id"] | "") != "gallery") {
      return false;
    }

    if (!sd.exists("/apps/gallery/ui.json")) {
      Serial.println("Gallery UI configuration missing");
      return false;
    }

    File uiFile = sd.open(
      "/apps/gallery/ui.json",
      FILE_READ
    );

    if (!uiFile) return false;

    error = deserializeJson(uiConfig, uiFile);

    uiFile.close();

    if (error) {
      Serial.println("Gallery UI JSON error");
      return false;
    }

    currentScreen = GALLERY;
    selectedImage = "";
    scrollOffset = 0;

    refreshFiles();
    draw();

    return true;
  }

  // ---------------------------------------------------
  // SCAN IMAGE DIRECTORY
  // ---------------------------------------------------

  void refreshFiles() {
    imageCount = 0;

    File directory = sd.open("/FILES");

    if (!directory || !directory.isDirectory()) {
      if (directory) directory.close();
      return;
    }

    File entry = directory.openNextFile();

    while (entry && imageCount < MAX_IMAGES) {
      if (!entry.isDirectory()) {
        String name = String(entry.name());
        name.toLowerCase();

        if (
          name.endsWith(".bmp") ||
          name.endsWith(".jpg") ||
          name.endsWith(".jpeg") ||
          name.endsWith(".png")
        ) {
          imageFiles[imageCount++] = String(entry.name());
        }
      }

      entry.close();
      entry = directory.openNextFile();
    }

    directory.close();
  }

  // ---------------------------------------------------
  // DRAW GALLERY
  // ---------------------------------------------------

  void draw() {
    if (currentScreen != GALLERY) return;

    display.fillScreen(TFT_BLACK);

    display.setFont(&fonts::Font2);
    display.setTextColor(TFT_CYAN, TFT_BLACK);

    display.drawString("GALLERY", 8, 5);

    display.drawFastHLine(
      0, 23, 320, TFT_DARKGREY
    );

    display.setTextColor(TFT_WHITE, TFT_BLACK);

    int columns = uiConfig["screen"]["columns"] | 3;

    if (columns < 1 || columns > 4) columns = 3;

    const int cellWidth = 100;
    const int cellHeight = 48;

    for (
      int i = scrollOffset;
      i < imageCount && i < scrollOffset + 9;
      i++
    ) {
      int position = i - scrollOffset;

      int x = 5 + (position % columns) * cellWidth;
      int y = 30 + (position / columns) * cellHeight;

      display.fillRoundRect(
        x, y, 94, 43, 5, TFT_DARKGREY
      );

      String name = imageFiles[i];

      if (name.length() > 14) {
        name = name.substring(0, 14);
      }

      display.drawCentreString(
        name,
        x + 47,
        y + 14
      );
    }

    if (imageCount == 0) {
      display.drawCentreString(
        "No pictures in /FILES/",
        160, 105
      );
    }

    display.fillRoundRect(
      5, 180, 150, 28, 5, TFT_BLUE
    );

    display.fillRoundRect(
      165, 180, 150, 28, 5, TFT_GREEN
    );

    display.setTextColor(TFT_WHITE, TFT_BLUE);
    display.drawCentreString(
      "OPEN",
      80, 186
    );

    display.setTextColor(TFT_BLACK, TFT_GREEN);
    display.drawCentreString(
      "SET WALLPAPER",
      240, 186
    );
  }

  // ---------------------------------------------------
  // TOUCH HANDLER
  // ---------------------------------------------------

  void touch(int x, int y) {
    if (currentScreen != GALLERY) return;

    // Image selection
    if (y >= 30 && y < 174) {
      int row = (y - 30) / 48;
      int column = x / 100;

      int index = scrollOffset + row * 3 + column;

      if (index >= 0 && index < imageCount) {
        selectedImage = "/FILES/" + imageFiles[index];
        draw();
      }

      return;
    }

    // Open selected image
    if (y >= 180 && y <= 212 && x < 160) {
      if (
        selectedImage.length() &&
        openImageCallback
      ) {
        openImageCallback(selectedImage);
      }

      return;
    }

    // Set wallpaper
    if (y >= 180 && y <= 212 && x >= 160) {
      if (
        selectedImage.length() &&
        wallpaperCallback
      ) {
        wallpaperCallback(selectedImage);
      }

      return;
    }
  }

  // ---------------------------------------------------
  // SCROLL
  // ---------------------------------------------------

  void scrollDown() {
    if (scrollOffset + 9 < imageCount) {
      scrollOffset += 9;
      draw();
    }
  }

  void scrollUp() {
    if (scrollOffset >= 9) {
      scrollOffset -= 9;
      draw();
    }
  }

  void close() {
    currentScreen = HOME;
  }

  bool isRunning() const {
    return currentScreen == GALLERY;
  }

private:

  enum Screen {
    HOME,
    GALLERY
  };

  DisplayType& display;
  fs::FS& sd;

  JsonDocument uiConfig;

  Screen currentScreen = HOME;

  bool galleryAvailable = false;

  String galleryManifest;

  static const int MAX_IMAGES = 60;

  String imageFiles[MAX_IMAGES];

  int imageCount = 0;
  int scrollOffset = 0;

  String selectedImage;

  ImageCallback openImageCallback = nullptr;
  WallpaperCallback wallpaperCallback = nullptr;
};

#endif
