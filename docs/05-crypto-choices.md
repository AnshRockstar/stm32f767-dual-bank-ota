# Crypto choices

| Job | Choice | Library | Why |
|---|---|---|---|
| Fingerprint | SHA-256 | own code (~150 lines) | standard, small, tested against `sha256sum` |
| Authenticity | ECDSA P-256 | micro-ecc v1.1 | small keys (64 B public), fast verify, widely used in secure boot |
| Secrecy | AES-128-CTR | tiny-AES-c | random access per packet, no padding, decrypt = encrypt |
| Transfer errors | CRC32 + per-packet XOR | own code | cheap early check, not security |

## Hash vs CRC
A CRC finds accidental errors, but anyone can compute a matching CRC for a
changed file. SHA-256 is a one-way fingerprint: finding a second file with the
same hash is not feasible. The signature covers the hash, not the CRC.

## Why ECDSA (asymmetric) for signing
The device only holds the **public** key. Even if the bootloader is read out,
the attacker cannot sign new firmware. With a symmetric MAC (e.g. HMAC), the
device would hold the same secret that creates valid images.

Why P-256 and not RSA-2048: public key 64 B vs 256 B, signature 64 B vs 256 B,
and verification fits easily in a 64 KB bootloader.

micro-ecc is built with only `secp256r1` enabled and `uECC_PLATFORM=0`
(plain C). The ARM inline assembly does not compile at -O0 (it needs more free
registers than the debug build leaves), and plain C at -O2 is fast enough.

## Why AES-CTR
- Each 16-byte block can be decrypted on its own: counter = nonce + block number.
  Our 256-byte packets arrive one by one, and a resent packet decrypts the same way.
- No padding: the last block can be short.
- Decrypt is the same operation as encrypt (XOR with the key stream).

Rejected modes:
- **ECB:** equal plaintext blocks give equal ciphertext blocks; patterns leak.
- **CBC:** each block depends on the previous one; needs padding.
- **GCM:** CTR plus a tag. Good, but the signature already detects tampering.

## Order: sign, then encrypt
```
PC:  plain app → hash + sign → encrypt app → send (header plain)
BL:  receive → decrypt each packet → write plain to flash → verify CRC + signature
```
The signature is checked on exactly the bytes the CPU will run.

## Fault-injection hardening
`image_sig_check()` returns the magic value `0x5A5A3C3C` (not 1) on success,
and `image_valid()` checks it twice. A single glitched instruction is unlikely
to turn a failure into that exact value twice.
