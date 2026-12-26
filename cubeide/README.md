# STM32CubeIDE projects

> This file describes the early Phase 3 layout. The current design (64 KB bootloader,
> signed + encrypted images, anti-rollback) is in the root `README.md` and `docs/`.

## Phase 3 notes

NUCLEO-F767ZI, flash in dual-bank mode (nDBANK = 0).

| Region | Address | Sectors |
|---|---|---|
| Bootloader (32 KB) | 0x08000000 | 0-1 |
| Journal (reserved) | 0x08008000 | 2-3 |
| Slot A (896 KB) | 0x08020000 | 5-11 |
| Slot B (896 KB) | 0x08120000 | 17-23 |
| Shared no-init RAM (32 B) | 0x2007FFE0 | - |

- `Secure_OTA/`: bootloader. Reads the magic note in no-init RAM, boots slot A then B, or enters update mode and receives an image over USART3 (ST-LINK VCP, 115200).
- `Secure_OTA_App/`: application with two build configurations, `SlotA` and `SlotB` (own linker scripts). Green LED in slot A, blue in slot B. Sending `U` reboots into update mode.
- `tools/ota.py`: `python ota.py COMx SlotA.bin SlotB.bin` picks the build for the empty slot and sends it.

Protocol after `READY`: `'S'` + size(u32 LE) -> erase; `'D'` + offset(u32) + len(u16) + data(<=256) + XOR -> write; `'E'` -> check size and reset vector, jump. Each step answers ACK 0x79 / NACK 0x1F. Retries are safe because every packet carries its offset.

`Drivers/` is not committed: open the `.ioc` in CubeIDE and use Generate Code to restore it.
