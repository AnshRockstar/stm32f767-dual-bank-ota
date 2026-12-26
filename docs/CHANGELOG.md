# Changelog

## v1.4-encrypted-ota
AES-128-CTR encrypted transfer (tiny-AES-c). Nonce per upload in the header;
each packet is decrypted before it is written. Wrong-key attack tested.

## v1.3-anti-rollback
Write-once `sec_version` counter in sector 4. Old images are refused at upload
and at boot; the counter is raised only after confirm.

## v1.2-signing
Bootloader grown to 64 KB. SHA-256 + ECDSA P-256 (micro-ecc) secure boot at
upload and every boot, double-checked SIG_OK. Upload refused if status flags
are pre-set. Five attack tests in ota.py.

## v0.4-dual-bank
Power-fail-safe dual-bank OTA: image header with CRC32, trial boot with IWDG,
confirm by app, rollback after 3 failed trials, upload counter (seq),
upgrade / controlled downgrade / stay.

## v0.3-uart-ota
UART OTA into the inactive slot (S/D/E protocol, interrupt ring buffer,
idempotent retries).
