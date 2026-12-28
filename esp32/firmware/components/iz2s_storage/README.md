# Dedicated read-only flash storage

This component accesses only the `iz2s_payload` and `iz2s_keys` partition
labels. It never writes flash, updates a partition table or initializes NVS.
Missing or invalid partitions are errors; there is no fallback to generic
`storage`, `keys`, M5Launcher data, or microSD.

The payload partition is exactly `IZ2S_STORAGE_SIZE` bytes. Its final 64 bytes
contain, in order, the eight ASCII bytes `IZ2SPAY1`, little-endian uint32 version
1, little-endian uint32 partition size, SHA-256 of the bytes preceding the
footer, and sixteen zero reserved bytes. The entire digest is verified at boot
and before each installation. Reads cannot reach or cross the footer. The
keys API reads exactly 76 bytes; the installer validates the CIVK record CRC.

`iz2s_storage_init()` and `validate()` are called by the installer owner task.
`read()` enforces overflow-safe bounds and fails closed after an I/O failure.
No raw partition pointer is exposed to installer or UI consumers.

Host regression tests compile the actual storage implementation against a
read-only partition mock and OpenSSL SHA-256. They cover corrupted content,
footer fields, absent/wrong-size partitions, truncated keys, I/O failures and
overflow/boundary reads. From the repository root:

```sh
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Iesp32/firmware/components/iz2s_storage/tests \
  -Iesp32/firmware/components/iz2s_storage/include -Iesp32/firmware/main \
  esp32/firmware/components/iz2s_storage/storage.c \
  esp32/firmware/components/iz2s_storage/tests/test_storage.c \
  -lcrypto -o /tmp/iz2s-storage-test
ASAN_OPTIONS=detect_leaks=0 /tmp/iz2s-storage-test
```
