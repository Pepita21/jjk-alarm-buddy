// Your pictures and sounds. Some can be part of the program (see src/), and
// more can be sent from a phone or computer. Those stay in the board's memory,
// also when it is unplugged.
#pragma once
#include <Arduino.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>

const size_t PICTURE_BYTES = 320 * 240 * 2;
const uint32_t SOUND_RATE = 16000;
const size_t SOUND_BYTES = 30 * SOUND_RATE * 2;  // at most 30 seconds

// A row of equal places in the board's memory, one item in each.
class Shelf {
  static const uint32_t MAGIC = 0x42554432;
  static const size_t SECTOR = 4096;
  struct Label { uint32_t magic, bytes, check; char name[24]; };
  const esp_partition_t *part_ = nullptr;
  size_t from_ = 0, room_ = 0;

  size_t place(int i) const { return from_ + i * (SECTOR + room_); }

 public:
  static const int MAX = 6;
  int count = 0;
  uint32_t bytes[MAX] = {};  // 0 is an empty place
  char names[MAX][24] = {};

  static size_t size(int count, size_t itemBytes) {
    return count * (SECTOR + (itemBytes + SECTOR - 1) / SECTOR * SECTOR);
  }

  void begin(const esp_partition_t *part, size_t from, int places, size_t itemBytes) {
    if (!part || from + size(places, itemBytes) > part->size) return;
    part_ = part;
    from_ = from;
    room_ = (itemBytes + SECTOR - 1) / SECTOR * SECTOR;
    count = places;
    for (int i = 0; i < count; i++) {
      Label l;
      if (esp_partition_read(part_, place(i), &l, sizeof l) != ESP_OK || l.magic != MAGIC || !l.bytes || l.bytes > itemBytes) continue;
      l.name[sizeof l.name - 1] = 0;
      bytes[i] = l.bytes;
      strcpy(names[i], l.name);
    }
  }

  bool load(int i, uint8_t *to) const {
    Label l;
    return i >= 0 && i < count && bytes[i] && esp_partition_read(part_, place(i), &l, sizeof l) == ESP_OK &&
           esp_partition_read(part_, place(i) + SECTOR, to, bytes[i]) == ESP_OK &&
           esp_rom_crc32_le(0, to, bytes[i]) == l.check;
  }

  int freePlace() const {
    for (int i = 0; i < count; i++) if (!bytes[i]) return i;
    return -1;
  }

  bool save(int i, const uint8_t *from, uint32_t size, const char *name) {
    if (i < 0 || i >= count || !size || size > room_) return false;
    size_t room = SECTOR + (size + SECTOR - 1) / SECTOR * SECTOR;
    if (esp_partition_erase_range(part_, place(i), room) != ESP_OK ||
        esp_partition_write(part_, place(i) + SECTOR, from, size) != ESP_OK) return false;
    Label l = {MAGIC, size, esp_rom_crc32_le(0, from, size), {}};
    strlcpy(l.name, name, sizeof l.name);
    // The label is written last, so half an item never counts.
    if (esp_partition_write(part_, place(i), &l, sizeof l) != ESP_OK) return false;
    bytes[i] = size;
    strcpy(names[i], l.name);
    return true;
  }

  bool forget(int i) {
    if (i < 0 || i >= count || esp_partition_erase_range(part_, place(i), SECTOR) != ESP_OK) return false;
    bytes[i] = 0;
    return true;
  }
};
const int PICTURE_PLACES = 6, SOUND_PLACES = 5;

inline void openShelves(Shelf &pictures, Shelf &sounds) {
  const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, nullptr);
  if (!part) part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  pictures.begin(part, 0, PICTURE_PLACES, PICTURE_BYTES);
  sounds.begin(part, Shelf::size(PICTURE_PLACES, PICTURE_BYTES), SOUND_PLACES, SOUND_BYTES);
}
