# Update flow and protocol

UART: USART3 via ST-LINK VCP, 115200 8N1. Bootloader answers ACK `0x79` / NACK `0x1F`.

```
PC (ota.py)                         Bootloader
'U' ─────────────────────────────►  (app) write note, reset → update mode
                       ◄──────────  "BL: update mode, target = slot X" + "READY"
'S' size(u32) flags(u8) ─────────►  erase target slot            → ACK
'D' off(u32) len(u16) data xor ──►  check xor + order, decrypt,
                                    write flash                   → ACK
   ... repeated, 256 bytes each ...
'E' ─────────────────────────────►  checks (below) → ACK → reset
                       ◄──────────  "boot slot X vN TRIAL 1/3"
```

`flags` bit 0 = downgrade allowed (`--downgrade`).

## Packet rules
- `off` must equal the bytes written so far. A resend of the last packet is
  ACKed without writing again, so retries are safe.
- The first two packets (0x000-0x1FF) are the plain header; later packets are
  decrypted in RAM before `flash_write`.

## Checks at 'E', in order
| Check | Fail message |
|---|---|
| all `size` bytes received | REJECT incomplete image |
| CRC32 + ECDSA signature (twice) | REJECT CRC/signature |
| confirmed/trial/bad/seq all 0xFFFFFFFF | REJECT preset flags |
| sec_version >= min_sec | REJECT sec_version too old (rollback) |
| version >= other slot, or downgrade flag | REJECT lower version (use --downgrade) |

On a reject after the image was fully written, the slot is also marked bad,
so it can never be picked at boot.

On success: `seq = other slot's seq + 1`, ACK, reset. The new image then goes
through the normal boot flow as a TRIAL.

## Why the running image is always safe
Only the inactive slot is erased. Until 'E' succeeds, the new slot has no
valid signature and a higher seq, so a power cut at any point boots the old slot.
