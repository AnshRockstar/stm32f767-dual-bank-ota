# Testing

All tests on a NUCLEO-F767ZI with `ota.py` over the ST-LINK VCP.

## Functional
| Test | Expected | Result |
|---|---|---|
| First image into empty board | boots TRIAL, confirms | pass |
| Upgrade A → B | B boots TRIAL 1/3, then confirmed | pass |
| Lower version without flag | REJECT lower version | pass |
| Lower version with `--downgrade` | accepted | pass |
| Power cut after update, reset | confirmed slot boots | pass |
| App hangs (BROKEN_TEST) | 3 trials → bad → old slot | pass |
| Encrypted OTA | `encrypted: ... -> ...` then TRIAL boot | pass |
| min_sec raised after confirm | `min_sec = 2` | pass |

## Attacks (`--attack=` option in ota.py)
| Attack | What ota.py does | Result |
|---|---|---|
| byte | flips 1 app byte after signing, fixes the CRC | refused (signature) |
| version | sets version 99 after signing | refused (signature) |
| wrongkey | signs with a new random key | refused (signature) |
| nosig | signature bytes all 0xFF | refused (signature) |
| flags | sets confirmed = 0 in the upload | `REJECT preset flags` |
| aeskey | encrypts with a random AES key | refused (CRC/signature) |
| old sec_version (`--sec=1`) | valid, signed, lower sec | `REJECT sec_version too old` |

The `flags` attack first passed: the board booted it as "confirmed" without a
trial. That found the gap that led to the preset-flags check.

## Not tested yet
- Power cut in the middle of an upload or during the counter write.
- Fault injection (glitching) on the signature check.
