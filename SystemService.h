#pragma once

#include <Arduino.h>
#include <FS.h>
#include <SD.h>

class SystemServices {
public:
  explicit SystemServices(fs::FS& filesystem)
    : storage(filesystem) {}

  bool fileExists(const String& path) {
    return storage.exists(path);
  }

  bool readText(const String& path, String& output) {
    File file = storage.open(path, FILE_READ);
    if (!file) return false;

    output = file.readString();
    file.close();
    return true;
  }

  bool writeText(const String& path, const String& data) {
    File file = storage.open(path, FILE_WRITE);
    if (!file) return false;

    size_t written = file.print(data);
    file.close();
    return written == data.length();
  }

  bool copyFile(const String& source, const String& destination) {
    File input = storage.open(source, FILE_READ);
    if (!input) return false;

    File output = storage.open(destination, FILE_WRITE);
    if (!output) {
      input.close();
      return false;
    }

    uint8_t buffer[512];

    while (input.available()) {
      size_t count = input.read(buffer, sizeof(buffer));
      if (!count) break;

      if (output.write(buffer, count) != count) {
        input.close();
        output.close();
        return false;
      }
    }

    input.close();
    output.close();
    return true;
  }

  bool removeFile(const String& path) {
    if (!storage.exists(path)) return false;
    return storage.remove(path);
  }

private:
  fs::FS& storage;
};
