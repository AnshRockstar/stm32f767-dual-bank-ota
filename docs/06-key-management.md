# Key management

| Key | Created by | Where it lives | Secret? | In git? |
|---|---|---|---|---|
| ECDSA private key | `keygen.py` | `keys/private.pem` on the build PC | **yes** | never |
| ECDSA public key | `keygen.py` | `keys/pubkey.h` → bootloader | no | yes (dev-only) |
| AES-128 key | `aeskey.py` | `keys/aes.key` + `aes_key.h` → bootloader | **yes** | never |

`.gitignore` excludes `keys/`, `*.pem`, `*.key` and `aes_key.h`.
The repo contains `aes_key.h.example` with an all-zero placeholder.

## Rules
1. The private key never leaves the signing PC. The device, the update
   server and any Wi-Fi bridge only forward signed images.
2. Run `keygen.py` and `aeskey.py` **once**. Both refuse to overwrite.
   New keys = every device needs a new bootloader.
3. The public key in this repo is a **development** key. A product uses its own.

## Where the trust comes from
The public key is compiled into the bootloader. It is never taken from the
image header: an attacker would just put their own key there.

## Weak points and what a product does instead
| Weak point here | Product practice |
|---|---|
| Private key is a file on a PC | HSM or signing service, access logged |
| One AES key in every device | per-device keys, or a key in OTP / secure element |
| AES key readable with a debugger | RDP level 1 or 2, see 11-lockdown.md |
| No key revocation | several public keys in the bootloader, plus a revocation counter |
