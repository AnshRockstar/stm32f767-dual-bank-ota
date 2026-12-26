# Threat model

## What we protect
| Asset | Why it matters |
|---|---|
| Code integrity | only the owner's firmware may run |
| Availability | an update must never leave the device unbootable |
| Firmware secrecy | the image must not be copied or reverse-engineered in transit |
| Version policy | known-vulnerable versions must not be re-installed |

## Who the attacker is
- Can read, change, replay or inject bytes on the update link (UART, Wi-Fi, file download)
- Has old, genuinely signed images
- Can cut power at any moment
- Does NOT have the private signing key or the AES key
- Physical/debug access: only if WRP + RDP are not enabled (see 11-lockdown.md)

## Attacks and defences
| Attack | Defence | Tested |
|---|---|---|
| Change code, fix the CRC | ECDSA signature over the plain image | yes |
| Change header version | version is inside the signature | yes |
| Sign with own key | BL trusts only its built-in public key | yes |
| Send unsigned image | signature check | yes |
| Pre-set confirmed/trial/bad/seq | upload refused unless all are 0xFFFFFFFF | yes |
| Install old signed image | sec_version counter (cannot go down) | yes |
| Encrypt with wrong AES key | decrypts to garbage, CRC/signature fail | yes |
| Power cut after an update | old slot untouched, boots normally after reset | yes |
| Power cut in the middle of an upload / counter write | new slot not valid until 'E'; counter only goes up | not yet (planned) |
| Crashing new firmware | trial boot + IWDG + 3 tries, then rollback | yes |
| Fault injection on the check | SIG_OK magic value, checked twice | design only |
| Read key with debugger | WRP + RDP 1 | not enabled (dev board) |

## Known limits
- One AES key for all devices: if it leaks, all devices' images can be decrypted.
  Production: per-device keys or a key in OTP / a secure element.
- Without RDP the AES key and the plain firmware can be read with a debugger.
- The header status words are unsigned by design; they are protected by the
  upload check and by write-once flash rules, not by the signature.
