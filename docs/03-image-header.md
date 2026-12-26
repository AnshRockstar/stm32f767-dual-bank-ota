# Image header

Every slot starts with a 0x200-byte header. The application's vector table
follows at slot + 0x200 (the Cortex-M7 needs VTOR aligned to 0x200 here).

| Offset | Field | Written by | Signed | Meaning |
|---|---|---|---|---|
| 0x00 | magic | ota.py | yes | 0x21474D49 ("IMG!") |
| 0x04 | version | ota.py | yes | feature version (from the app's VERS marker) |
| 0x08 | size | ota.py | yes | app bytes after the header |
| 0x0C | crc32 | ota.py | no* | zlib CRC32 of the plain app |
| 0x10 | confirmed | app | no | 0 = app ran fine and confirmed itself |
| 0x14 | trial[3] | bootloader | no | one word written before each trial boot |
| 0x20 | bad | bootloader | no | 0 = never boot this slot again |
| 0x24 | seq | bootloader | no | upload counter, highest wins |
| 0x28 | signature[64] | ota.py | - | ECDSA P-256 r‖s, big-endian |
| 0x68 | sec_version | ota.py | yes | security version for anti-rollback |
| 0x6C | nonce[16] | ota.py | no | AES-CTR start counter, new per upload |
| 0x7C..0x1FF | padding | - | - | 0xFF |

\* The CRC is a fast first check against transfer errors. It protects nothing
against an attacker; the signature does.

## What is signed
```
SHA-256( magic | version | size | sec_version | plain app )
```
Signing `sec_version` stops an attacker from raising it on an old image.

## Why some words are not signed
`confirmed`, `trial[]`, `bad` and `seq` change on the device after the upload,
so they cannot be covered by a signature made on the PC. They are protected
in two other ways:
1. **Write-once:** each is a flash word that only goes 0xFFFFFFFF → value.
   Flash can only clear bits without an erase, so no state can go back.
2. **Upload check:** at 'E' the bootloader refuses any image where one of these
   words is not 0xFFFFFFFF, and marks it bad.

The nonce is not signed either: a wrong nonce only produces garbage after
decryption, which then fails the CRC and the signature.

## Reading flags safely
```c
#define FLAG_IS_CONFIRMED(w)  ((w) == 0)            /* only an exact 0 counts */
#define FLAG_IS_USED(w)       ((w) != 0xFFFFFFFF)   /* anything written counts */
```
A power cut during a write can leave a half-written word. Both macros choose the
safe side: a half-written `confirmed` is not trusted, a half-written `trial` or
`bad` is counted as used.
