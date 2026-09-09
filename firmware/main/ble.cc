#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "manager.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "store/config/ble_store_config.h"
#include <algorithm>
#include <cstring>
#include <mutex>

extern "C" void ble_store_config_init(void);

namespace manager {
// Canonical UUIDs: F4280001/2/3-A6FE-4CF1-9CD4-67BABE014000.
static const ble_uuid128_t service =
    BLE_UUID128_INIT(0x00, 0x40, 0x01, 0xbe, 0xba, 0x67, 0xd4, 0x9c, 0xf1, 0x4c,
                     0xfe, 0xa6, 0x01, 0x00, 0x28, 0xf4);
static const ble_uuid128_t rx_uuid =
    BLE_UUID128_INIT(0x00, 0x40, 0x01, 0xbe, 0xba, 0x67, 0xd4, 0x9c, 0xf1, 0x4c,
                     0xfe, 0xa6, 0x02, 0x00, 0x28, 0xf4);
static const ble_uuid128_t tx_uuid =
    BLE_UUID128_INIT(0x00, 0x40, 0x01, 0xbe, 0xba, 0x67, 0xd4, 0x9c, 0xf1, 0x4c,
                     0xfe, 0xa6, 0x03, 0x00, 0x28, 0xf4);
static std::mutex mutex;
static note4::Transfer incoming;
static std::string response;
static uint8_t status = 0, own_address = 0;
static uint32_t response_offset = 0, generation = 0;
static bool data_read = false, receiving = false;
static std::atomic<bool> started{false}, worker_running{false};
static uint64_t last_packet = 0;
static std::atomic<uint16_t> connection{BLE_HS_CONN_HANDLE_NONE};
static std::atomic<int> ble_state{0}, ble_error{0}; // off, starting, advertising, pairing, connected, failed
static uint64_t now_ms() { return esp_timer_get_time() / 1000; }
static uint32_t get32(const uint8_t *p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}
static void put32(uint8_t *p, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    p[i] = v >> (8 * i);
}
static void end_receive() {
  if (receiving) {
    receiving = false;
    end_transfer();
  }
}
static void reset_transfer() {
  end_receive();
  incoming.clear();
  response.clear();
  status = 0;
  data_read = false;
  generation++;
}
struct Work {
  std::string request;
  uint32_t generation;
};
static void execute_request(void *arg) {
  std::unique_ptr<Work> work((Work *)arg);
  auto result = rpc(std::move(work->request), true);
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (generation == work->generation) {
      response = std::move(result);
      status = 3;
      data_read = false;
    }
    worker_running = false;
  }
}
static void execute_task(void *arg) {
  execute_request(arg); // Destroy C++ locals before FreeRTOS deletes this task.
  vTaskDelete(nullptr);
}
static int access(uint16_t conn, uint16_t, ble_gatt_access_ctxt *ctx, void *) {
  if (!management_open())
    return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
  ble_gap_conn_desc desc = {};
  if (ble_gap_conn_find(conn, &desc) || !desc.sec_state.encrypted ||
      !desc.sec_state.authenticated)
    return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
  std::lock_guard<std::mutex> lock(mutex);
  last_packet = now_ms();
  if (ctx->op == BLE_GATT_ACCESS_OP_READ_CHR) {
    uint8_t out[185] = {};
    size_t length = 9;
    if (data_read && status == 3) {
      out[0] = 5;
      put32(out + 1, response_offset);
      size_t count = std::min<size_t>(180, response.size() - response_offset);
      memcpy(out + 5, response.data() + response_offset, count);
      length = 5 + count;
    } else {
      out[0] = status;
      put32(out + 1, response.size());
      put32(out + 5,
            note4::crc32((const uint8_t *)response.data(), response.size()));
    }
    return os_mbuf_append(ctx->om, out, length) == 0
               ? 0
               : BLE_ATT_ERR_INSUFFICIENT_RES;
  }
  uint8_t packet[512];
  uint16_t length = 0;
  if (ble_hs_mbuf_to_flat(ctx->om, packet, sizeof(packet), &length) || !length)
    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
  switch (packet[0]) {
  case 1:
    if (length != 9 || worker_running)
      return BLE_ATT_ERR_UNLIKELY;
    reset_transfer();
    if (!incoming.begin(get32(packet + 1), get32(packet + 5)))
      return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if (!begin_transfer()) {
      incoming.clear();
      return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    }
    status = 1;
    receiving = true;
    return 0;
  case 2:
    if (status != 1 || length < 6 ||
        !incoming.append(get32(packet + 1), packet + 5, length - 5))
      return BLE_ATT_ERR_INVALID_OFFSET;
    return 0;
  case 3: {
    if (status == 2 || status == 3) {
      data_read = false;
      return 0;
    }
    if (status != 1 || !incoming.complete()) {
      status = 4;
      end_receive();
      return BLE_ATT_ERR_UNLIKELY;
    }
    auto work = new (std::nothrow)
        Work{std::string(incoming.bytes().begin(), incoming.bytes().end()),
             generation};
    if (!work) {
      end_receive();
      status = 4;
      return BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    status = 2;
    worker_running = true;
    incoming.clear();
    if (xTaskCreate(execute_task, "note4_ble_rpc", 6144, work, 4, nullptr) !=
        pdPASS) {
      delete work;
      worker_running = false;
      end_receive();
      status = 4;
      return BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return 0;
  }
  case 4:
    if (length != 5 || status != 3 || get32(packet + 1) > response.size())
      return BLE_ATT_ERR_INVALID_OFFSET;
    response_offset = get32(packet + 1);
    data_read = true;
    return 0;
  case 5:
    data_read = false;
    return 0;
  case 6:
    if (worker_running)
      return BLE_ATT_ERR_UNLIKELY;
    reset_transfer();
    return 0;
  default:
    return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
  }
}
static ble_gatt_chr_def chars[3] = {};
static ble_gatt_svc_def services[2] = {};
static int gap(ble_gap_event *, void *);
static void advertise() {
  if (!started)
    return;
  ble_hs_adv_fields fields = {};
  fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
  fields.uuids128 = (ble_uuid128_t *)&service;
  fields.num_uuids128 = 1;
  fields.uuids128_is_complete = 1;
  ble_gap_adv_set_fields(&fields);
  ble_hs_adv_fields scan = {};
  const char *name = "NOTE4 Manager";
  scan.name = (const uint8_t *)name;
  scan.name_len = strlen(name);
  scan.name_is_complete = 1;
  ble_gap_adv_rsp_set_fields(&scan);
  ble_gap_adv_params params = {};
  params.conn_mode = BLE_GAP_CONN_MODE_UND;
  params.disc_mode = BLE_GAP_DISC_MODE_GEN;
  params.itvl_min = 160;
  params.itvl_max = 240;
  const int result = ble_gap_adv_start(own_address, nullptr, BLE_HS_FOREVER, &params, gap, nullptr);
  ble_error = result;
  ble_state = result == 0 ? 2 : 5;
}
static int gap(ble_gap_event *event, void *) {
  switch (event->type) {
  case BLE_GAP_EVENT_CONNECT:
    if (!event->connect.status) {
      connection = event->connect.conn_handle;
      ble_state = 3;
      ble_gap_security_initiate(connection);
    } else
      advertise();
    break;
  case BLE_GAP_EVENT_DISCONNECT: {
    std::lock_guard<std::mutex> lock(mutex);
    connection = BLE_HS_CONN_HANDLE_NONE;
    reset_transfer();
    pairing_code(0);
    advertise();
    break;
  }
  case BLE_GAP_EVENT_ENC_CHANGE:
    ble_error = event->enc_change.status;
    ble_state = event->enc_change.status == 0 ? 4 : 5;
    pairing_code(0);
    break;
  case BLE_GAP_EVENT_ADV_COMPLETE:
    advertise();
    break;
  case BLE_GAP_EVENT_REPEAT_PAIRING:
    return BLE_GAP_REPEAT_PAIRING_IGNORE;
  case BLE_GAP_EVENT_PASSKEY_ACTION: {
    if (event->passkey.params.action != BLE_SM_IOACT_DISP)
      return BLE_HS_ENOTSUP;
    ble_sm_io io = {};
    io.action = BLE_SM_IOACT_DISP;
    io.passkey = 100000 + esp_random() % 900000;
    pairing_code(io.passkey);
    return ble_sm_inject_io(event->passkey.conn_handle, &io);
  }
  default:
    break;
  }
  return 0;
}
static void sync() {
  const int result = ble_hs_id_infer_auto(0, &own_address);
  if (!result) advertise();
  else { ble_error = result; ble_state = 5; }
}
static void host(void *) {
  nimble_port_run();
  nimble_port_freertos_deinit();
}
void ble_start() {
  if (started)
    return;
  ble_state = 1;
  const auto result = nimble_port_init();
  if (result != ESP_OK) {
    ble_error = result;
    ble_state = 5;
    return;
  }
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_svc_gap_device_name_set("NOTE4 Manager");
  chars[0].uuid = &rx_uuid.u;
  chars[0].access_cb = access;
  chars[0].flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                   BLE_GATT_CHR_F_WRITE_AUTHEN;
  chars[1].uuid = &tx_uuid.u;
  chars[1].access_cb = access;
  chars[1].flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                   BLE_GATT_CHR_F_READ_AUTHEN;
  services[0].type = BLE_GATT_SVC_TYPE_PRIMARY;
  services[0].uuid = &service.u;
  services[0].characteristics = chars;
  if (ble_gatts_count_cfg(services) || ble_gatts_add_svcs(services)) {
    nimble_port_deinit();
    ble_state = 5;
    return;
  }
  ble_hs_cfg.sync_cb = sync;
  ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_mitm = 1;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_our_key_dist =
      BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist =
      BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_store_config_init();
  started = true;
  nimble_port_freertos_init(host);
}
void ble_stop() {
  if (!started)
    return;
  started = false;
  ble_state = 0;
  pairing_code(0);
  ble_gap_adv_stop();
  if (connection != BLE_HS_CONN_HANDLE_NONE)
    ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
  nimble_port_stop();
  nimble_port_deinit();
  std::lock_guard<std::mutex> lock(mutex);
  reset_transfer();
  connection = BLE_HS_CONN_HANDLE_NONE;
  ble_state = 0;
}
bool ble_active() { return started.load(); }
std::string ble_status() {
  const char *states[] = {"Off", "Starting", "Ready to connect", "Pairing", "Connected", "Bluetooth failed"};
  return states[ble_state.load()];
}
void ble_forget() {
  if (started)
    ble_store_clear();
}
void ble_tick() {
  std::lock_guard<std::mutex> lock(mutex);
  if (receiving && now_ms() - last_packet > 15000) {
    reset_transfer();
    status = 4;
  }
}
} // namespace manager
