# Secure dual-bank OTA bootloader for STM32F767 (NUCLEO-F767ZI)

A power-fail-safe, dual-bank firmware update bootloader with secure boot,
written from scratch in C (STM32CubeIDE, HAL) plus a Python update tool.

The running application is never overwritten. Every image is **signed**
(ECDSA P-256), **encrypted** in transit (AES-128-CTR), checked on **every boot**,
protected against **rollback**, and falls back to the last good firmware if a new
one fails to start.

## Features

| Area | What it does |
|---|---|
| Dual-bank A/B slots | Update always goes to the inactive slot in the other flash bank |
| Image header | magic, version, size, CRC32, status flags, signature, sec_version, nonce |
| Trial boot | New image boots in TRIAL with the IWDG running; the app must confirm within ~8 s |
| Automatic rollback | 3 failed trials → slot marked bad → previous image boots |
| Secure boot | SHA-256 + ECDSA P-256 (micro-ecc) verified at upload **and** at every boot |
| Glitch hardening | Signature result is a magic value, checked twice |
| Anti-rollback | Write-once `sec_version` counter in flash; raised only after confirm |
| Encrypted OTA | AES-128-CTR (tiny-AES-c), fresh random nonce per update |
| Upload integrity | Packets carry offset + XOR checksum; retries are idempotent |
| Tamper checks | Uploads with pre-set status flags are refused |

## Flash map (dual-bank, nDBANK = 0)

```
0x0800_0000  Bootloader            64 KB   sectors 0-3    (root of trust)
0x0801_0000  Anti-rollback counter 64 KB   sector 4
0x0802_0000  Slot A               896 KB   sectors 5-11   (bank 1)
0x0812_0000  Slot B               896 KB   sectors 17-23  (bank 2)
0x2007_FFE0  Shared no-init RAM    32 B    app -> bootloader "update" note
```
Each slot = 0x200-byte header + application. Details: [docs/02-flash-map.md](docs/02-flash-map.md)

## How an update works

```
PC (ota.py)                                   Bootloader
sign plain app (ECDSA)  ─┐
encrypt app (AES-CTR)   ─┤  'U'  ──────────►  app reboots into update mode
                         │  'S' size  ─────►  erase inactive slot
                         │  'D' packets ───►  decrypt in RAM, write flash
                         └  'E'  ──────────►  CRC + signature + flags + sec_version
                                              + downgrade checks → reset
                                              TRIAL boot → app confirms → done
```

## Repository layout

```
cubeide/Secure_OTA/       bootloader (STM32CubeIDE project)
cubeide/Secure_OTA_App/   demo app, build configs SlotA / SlotB
cubeide/tools/            ota.py, keygen.py, aeskey.py
docs/                     design notes, threat model, tests, interview notes
```

## Quick start

1. **Hardware:** NUCLEO-F767ZI, set option byte nDBANK = 0 (dual bank), BOR level 3.
2. **Python:** `pip install pyserial cryptography`
3. **Keys (once):**
   ```
   cd cubeide/tools
   python keygen.py     # keys/private.pem (SECRET) + keys/pubkey.h
   python aeskey.py     # keys/aes.key (SECRET) + keys/aes_key.h
   ```
   Copy `pubkey.h` and `aes_key.h` into `Secure_OTA/Core/Inc/`.
4. **Build:** open both projects in STM32CubeIDE, Generate Code from the `.ioc`
   (restores `Drivers/`), build the bootloader and both app configs.
5. **Flash** the bootloader once (ST-LINK). Erase sector 4 once.
6. **Update over UART:**
   ```
   python ota.py COM4 SlotA/Secure_OTA_App.bin SlotB/Secure_OTA_App.bin
   ```
   Options: `--downgrade`, `--sec=N`, `--attack=byte|version|wrongkey|nosig|flags|aeskey`

> **Keys:** private keys are never committed (`keys/`, `*.pem`, `*.key`, `aes_key.h`
> are git-ignored). `pubkey.h` in the repo is a **dev-only** key.

## Tested on hardware

| Test | Result |
|---|---|
| Upgrade A → B, downgrade with flag, stay after power cut | ✅ |
| Crashing app → 3 trials → rollback to previous image | ✅ |
| 1 app byte changed, CRC fixed | refused (signature) ✅ |
| Version changed after signing | refused ✅ |
| Signed with a different key | refused ✅ |
| No signature | refused ✅ |
| Pre-set `confirmed` flag | refused ✅ |
| Older `sec_version` (even with higher version) | refused ✅ |
| Wrong AES key | refused ✅ |

Full logs: [docs/10-testing.md](docs/10-testing.md)

## Documentation

1. [Overview](docs/01-overview.md)
2. [Flash map](docs/02-flash-map.md)
3. [Image header](docs/03-image-header.md)
4. [Threat model](docs/04-threat-model.md)
5. [Crypto choices](docs/05-crypto-choices.md)
6. [Key management](docs/06-key-management.md)
7. [Boot flow](docs/07-boot-flow.md)
8. [Update flow](docs/08-update-flow.md)
9. [Rollback and anti-rollback](docs/09-rollback.md)
10. [Testing](docs/10-testing.md)
11. [Lock-down: WRP + RDP (production)](docs/11-lockdown.md)
12. [Interview cheat sheet](docs/12-interview-cheatsheet.md)

## Not done on this dev board (by design)

Write protection of the bootloader sectors and readout protection (RDP level 1)
are described in [docs/11-lockdown.md](docs/11-lockdown.md) but not enabled, so the
board stays easy to reflash. Without them, a debugger can read the AES key.
A product must enable them.

## Libraries

- [micro-ecc](https://github.com/kmackay/micro-ecc) v1.1 (BSD-2), secp256r1 only
- [tiny-AES-c](https://github.com/kokke/tiny-AES-c) (Unlicense), CTR only
- SHA-256: own implementation, checked against `sha256sum`

## Author

AnshRockstar
