// EspOtp.h: rolling login code for your own server (like a bank OTP).
// The device key stays inside the board; each login sends a new one-time code:
//   "T1:<unix time>:<random>:<HMAC-SHA256>"   good for 5 minutes, works only once.
// The server needs the clock to be right (within 5 min): WiFi boards use NTP, the bike
// tracker uses GPS or the SIM network time.
//
//   #include "EspOtp.h"
//   String pw = otpPassword(MQTT_ID, MQTT_PASS, time(nullptr));   // "" while the clock is not set yet
//   if (pw == "") pw = MQTT_PASS;                                   // plain key until the clock is set
//   mqtt.connect(MQTT_ID, MQTT_ID, pw.c_str(), ...);
//
// In the app: Device settings > Login security shows "rolling code" once it works; then you can
// tick "Only accept rolling code". Works on ESP32, ESP8266 and Pico W, no extra library.
#pragma once
#include <Arduino.h>
#if defined(ESP8266)
  #include <bearssl/bearssl_hmac.h>
#elif defined(ARDUINO_ARCH_RP2040)
  #include <bearssl/bearssl.h>   // Pico W: BearSSL is part of the core
#else
  #include "mbedtls/md.h"
  #include "esp_system.h"   // esp_random()
#endif

static void otpHmac(const uint8_t* key, size_t klen, const uint8_t* msg, size_t mlen, uint8_t out[32]) {
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  br_hmac_key_context kc;
  br_hmac_key_init(&kc, &br_sha256_vtable, key, klen);
  br_hmac_context c;
  br_hmac_init(&c, &kc, 0);
  br_hmac_update(&c, msg, mlen);
  br_hmac_out(&c, out);
#else
  // HMAC-SHA256 built on the plain SHA-256 call, which every ESP32 core has
  // (the ready HMAC call was removed in the newest ESP32 cores, mbedtls 4)
  const mbedtls_md_info_t* sha = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  uint8_t k[64] = {0}, inner[32];
  if (klen > 64) mbedtls_md(sha, key, klen, k); else memcpy(k, key, klen);
  uint8_t* buf = (uint8_t*)malloc(64 + (mlen > 32 ? mlen : 32));
  if (!buf) { memset(out, 0, 32); return; }
  for (int i = 0; i < 64; i++) buf[i] = k[i] ^ 0x36;
  memcpy(buf + 64, msg, mlen);
  mbedtls_md(sha, buf, 64 + mlen, inner);
  for (int i = 0; i < 64; i++) buf[i] = k[i] ^ 0x5c;
  memcpy(buf + 64, inner, 32);
  mbedtls_md(sha, buf, 64 + 32, out);
  free(buf);
#endif
}

static String otpPassword(const char* id, const char* key, uint32_t unixTime) {
  if (unixTime < 1700000000UL) return "";             // clock not set yet
  uint8_t secret[32], mac[32];
  otpHmac((const uint8_t*)key, strlen(key), (const uint8_t*)"esp-otp-v1", 10, secret);
#if defined(ESP8266)
  uint32_t r = RANDOM_REG32 ^ micros();
#elif defined(ARDUINO_ARCH_RP2040)
  uint32_t r = rp2040.hwrand32();
#else
  uint32_t r = esp_random();
#endif
  char nonce[9];
  snprintf(nonce, sizeof nonce, "%08lx", (unsigned long)r);
  String msg = String(id) + ":" + String(unixTime) + ":" + nonce;
  otpHmac(secret, 32, (const uint8_t*)msg.c_str(), msg.length(), mac);
  memset(secret, 0, sizeof secret);
  char hex[33];
  for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", mac[i]);
  return String("T1:") + String(unixTime) + ":" + nonce + ":" + hex;
}
