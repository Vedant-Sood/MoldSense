#pragma once
#include <cstring>
#include <stddef.h>
#include <stdint.h>
#include <vector>
#define ESP_OK 0
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_SUBTYPE_DATA_SPIFFS 0x82
struct esp_partition_t {
  size_t size;
};
struct FakePartition {
  inline static bool present = true, failRead = false;
  inline static std::vector<uint8_t> bytes = std::vector<uint8_t>(0x160000, 0xFF);
};
inline const esp_partition_t *esp_partition_find_first(int, int, const char *) {
  static esp_partition_t p;
  p.size = FakePartition::bytes.size();
  return FakePartition::present ? &p : nullptr;
}
inline int esp_partition_read(const esp_partition_t *, size_t at, void *out, size_t n) {
  if (FakePartition::failRead)
    return -1;
  memcpy(out, FakePartition::bytes.data() + at, n);
  return ESP_OK;
}
