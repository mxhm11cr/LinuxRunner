// SPDX-License-Identifier: GPL-3.0-or-later
// On-device remote pairing (iOS 27 and later) for the built-in JIT:
// deps/lr-pairing (Rust, idevice), linked as build/lr-pairing/liblr_pairing.a.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct LRPairing LRPairing;
typedef void (*LRPairingPinCallback)(const char *pin, void *context);

/// New host identity and a listener on all IPv4 interfaces. NULL on failure,
/// with *error set (free with lr_pairing_string_free).
LRPairing *lr_pairing_new(const char *name, char **error);
uint16_t lr_pairing_port(const LRPairing *session);
/// The Bonjour instance name to publish (_remotepairing-pairable-host._tcp).
const char *lr_pairing_service_name(const LRPairing *session);
size_t lr_pairing_txt_count(const LRPairing *session);
const char *lr_pairing_txt_key(const LRPairing *session, size_t index);
const char *lr_pairing_txt_value(const LRPairing *session, size_t index);
/// Blocks until paired (0), failed (1, *error set) or cancelled (2). On success
/// *out_plist/*out_len hold the pairing file (lr_pairing_bytes_free) and
/// *out_device_name the device's name (lr_pairing_string_free).
int32_t lr_pairing_accept(const LRPairing *session, LRPairingPinCallback pin_callback, void *pin_context,
                          uint8_t **out_plist, size_t *out_len, char **out_device_name, char **error);
/// Ends a running or future accept with 2. Any thread.
void lr_pairing_cancel(const LRPairing *session);
/// Only after accept has returned (or was never called).
void lr_pairing_free(LRPairing *session);
void lr_pairing_bytes_free(uint8_t *bytes, size_t len);
void lr_pairing_string_free(char *string);
