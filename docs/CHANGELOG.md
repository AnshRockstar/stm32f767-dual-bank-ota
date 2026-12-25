# Changelog

## v0.4-dual-bank
Power-fail-safe dual-bank OTA: image header with CRC32, trial boot with IWDG,
confirm by app, rollback after 3 failed trials, upload counter (seq),
upgrade / controlled downgrade / stay.

## v0.3-uart-ota
UART OTA into the inactive slot (S/D/E protocol, interrupt ring buffer,
idempotent retries).
