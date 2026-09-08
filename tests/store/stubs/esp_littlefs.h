#pragma once
#include <cstddef>
using esp_err_t = int;
constexpr int ESP_OK = 0;
struct esp_vfs_littlefs_conf_t {
  const char *base_path;
  const char *partition_label;
  bool format_if_mount_failed;
};
inline int esp_vfs_littlefs_register(const esp_vfs_littlefs_conf_t *) {
  return 0;
}
inline int esp_vfs_littlefs_unregister(const char *) { return 0; }
inline int esp_littlefs_format(const char *) { return 0; }
inline int esp_littlefs_info(const char *, size_t *total, size_t *used) {
  *total = 10 * 1024 * 1024;
  *used = 0;
  return 0;
}
