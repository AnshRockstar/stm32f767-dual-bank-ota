# Lock-down: WRP and RDP (production step)

Not enabled on this dev board, on purpose. Everything above assumes the
bootloader cannot be changed or read. These two option-byte features make that true.

## WRP: write protection
Marks flash sectors as read-only. Set for sectors 0-3 (bootloader) and
optionally sector 4 (counter), the bootloader cannot be erased or replaced,
even by code running on the chip.
Without it: malware or a bad app could overwrite the bootloader and remove
every check.

## RDP: readout protection
| Level | Effect | Reversible? |
|---|---|---|
| 0 | no protection | - |
| 1 | debugger cannot read flash; boot from RAM/system memory blocked from reading flash | yes, but going back to 0 erases the whole flash |
| 2 | debug port off for ever, option bytes frozen | **no, permanent** |

Without RDP: anyone with an ST-LINK can read the AES key and the plain firmware.

## Order for a product
1. Flash the final bootloader.
2. Erase sector 4 (counter = 0).
3. Set WRP on sectors 0-3.
4. Set RDP level 1 (level 2 only when the design is final).

## Why it is not done here
- RDP 1 → 0 wipes the board each time; RDP 2 would make the board useless for
  development.
- The lesson is the same: the root of trust is only as strong as its protection.

## Same idea on application processors
| Step | STM32 (this project) | STM32MP1 / i.MX8 |
|---|---|---|
| First code | bootloader in flash, WRP | boot ROM in silicon |
| Trust anchor | public key in WRP bootloader | key hash in OTP fuses |
| Chain | bootloader → app | ROM → TF-A/SPL → U-Boot → kernel (FIT) → rootfs (dm-verity) |
| Debug lock | RDP | JTAG fuses / secure boot "closed" mode |
