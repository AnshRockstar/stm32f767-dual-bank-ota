# Interview cheat sheet

**Why two slots?** The running image is never erased, so a power cut or bad
download can always fall back to it.

**How do you survive a power cut during an update?** Only the inactive slot is
written. It becomes bootable only after 'E' checks pass. Status changes are
single flash words going 1 → 0.

**CRC vs hash vs signature?** CRC: accidental errors. Hash: fingerprint, hard
to fake. Signature: proves who made the hash, using a private key only the owner has.

**Why is the public key in the bootloader and not in the header?** An attacker
would put their own key in the header. Trust must come from something they
cannot change.

**What does the signature cover?** magic, version, size, sec_version and the
plain app. Not the status flags, because the device changes them.

**Then how are the flags protected?** Write-once flash words, and the upload is
refused if any of them is already written.

**Rollback vs anti-rollback?** Rollback: automatic return to the old image when
the new one fails. Anti-rollback: refusing old images on purpose, via sec_version.

**Why raise min_sec only after confirm?** Otherwise a failing new image could
not roll back.

**Why AES-CTR?** Random access per packet, no padding, small code. Tampering is
caught by the signature, so GCM's tag is not needed.

**What is a nonce?** A number used once. Public, but new for every update,
because reusing key + nonce lets an attacker XOR two ciphertexts.

**Sign then encrypt, or encrypt then sign?** Here: sign the plain image, then
encrypt. The bootloader verifies exactly what will run.

**Biggest weakness?** One AES key in every device, readable without RDP.
Fix: per-device keys / OTP / secure element, and RDP + WRP.

**What is glitch hardening here?** SIG_OK magic value checked twice, so one
skipped instruction does not turn "fail" into "pass".

**Why IWDG and not WWDG?** IWDG runs from its own LSI clock and cannot be
stopped once started, so a hung app always resets.

**How would this work over Wi-Fi?** The same signed + encrypted image; the
transport just delivers bytes. The private key stays on the build server.

**How does this map to Linux secure boot?** ROM → TF-A/SPL → U-Boot → signed
FIT kernel → dm-verity rootfs: the same chain of trust, one more link per stage.
