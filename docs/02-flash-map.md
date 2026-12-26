# Flash map

Board: NUCLEO-F767ZI (STM32F767ZI, 2 MB flash).
Option byte **nDBANK = 0**: dual-bank mode, two 1 MB banks.
Each bank: 4 x 16 KB, 1 x 64 KB, 7 x 128 KB sectors (12 per bank, 24 in total).

| Region | Address | Size | Sectors | Notes |
|---|---|---|---|---|
| Bootloader | 0x0800_0000 | 64 KB | 0-3 | Root of trust; holds public key + AES key |
| Anti-rollback counter | 0x0801_0000 | 64 KB | 4 | Write-once words, see 09-rollback.md |
| Slot A | 0x0802_0000 | 896 KB | 5-11 (bank 1) | 0x200 header + app at 0x0802_0200 |
| Bank 2 small sectors | 0x0810_0000 | 128 KB | 12-16 | Unused |
| Slot B | 0x0812_0000 | 896 KB | 17-23 (bank 2) | 0x200 header + app at 0x0812_0200 |

RAM: 0x2000_0000, 512 KB - 32 B. The last 32 bytes (0x2007_FFE0) are a
`.noinit` region (`boot_shared_t`) that carries the "update requested" note
from the app to the bootloader across a reset.

## Why two slots in two banks
- The running app is never erased: the update always goes into the other slot.
- Each slot sits in its own bank, so erasing one bank does not stall code
  running from the other.
- One app source, two build configurations (SlotA / SlotB) with their own
  linker scripts; the app sets `SCB->VTOR` from `g_pfnVectors` at start-up.
- No hardware bank swap (SYSCFG_MEMRMP.SWP_FB): the bootloader picks the slot.

## History
The bootloader started at 32 KB with a journal in sectors 2-3. The journal was
replaced by per-slot header flags (Phase 4), and the bootloader grew to 64 KB
when the crypto code was added.
