
# Overview

## Goal
A firmware update system for the STM32F767 that a real product could use:
- an update can never brick the board (power cut, bad image, crashing app)
- only firmware signed by the owner can run
- old, vulnerable firmware cannot be re-installed
- the firmware cannot be read while it travels over the update link

## Scope
In scope:
- Bootloader (64 KB) in sectors 0-3: boot decision, UART update, crypto checks
- Two application slots (A in bank 1, B in bank 2), each with a 0x200-byte header
- PC tool (`ota.py`) that signs, encrypts and sends an image
- Demo application with SlotA / SlotB build configurations

Out of scope (documented, not enabled on the dev board):
- Write protection (WRP) of the bootloader sectors and readout protection (RDP 1),
  see `11-lockdown.md`
- Network transport (Wi-Fi / cellular): the image format is transport-agnostic,
  any link that delivers the same bytes works

## Milestones
| Tag | What it added |
|---|---|
| v0.3-uart-ota | UART update into the inactive slot, idempotent packets |
| v0.4-dual-bank | header + CRC32, trial boot with IWDG, confirm, rollback, seq |
| v1.2-signing | SHA-256 + ECDSA P-256 secure boot, flag tamper check |
| v1.3-anti-rollback | write-once sec_version counter |
| v1.4-encrypted-ota | AES-128-CTR encrypted transfer |

## Design rules
1. Never erase the running image: always update the other slot.
2. Decide only on data that is checked: CRC + signature before any boot or switch.
3. Every status change is a single flash word going 1 -> 0 (power-cut safe).
4. Secrets stay off the device where possible: the private key never leaves the PC.
