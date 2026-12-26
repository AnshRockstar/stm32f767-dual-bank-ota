"""ota.py - put the board in update mode and send the right .bin."""
import hashlib
import struct
import sys
import time
import serial                                # pip install pyserial
import zlib
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
import hashlib
import os
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

SEC_VERSION = next((int(a.split("=")[1]) for a in sys.argv if a.startswith("--sec=")), 1)
IMG_MAGIC = 0x21474D49
HDR_SIZE = 0x200
ACK, NACK = 0x79, 0x1F
CHUNK = 256

def read_version(app):
    """Return the version number from the app binary."""
    i= app.find(b"VERS")
    if i<0:
        print("WARN: no VERS marker in app, using version 1")
        return 1
        
    return struct.unpack_from("<I", app, i+4)[0]





def load_key():
    with open("keys/private.pem", "rb") as f:
        return serialization.load_pem_private_key(f.read(), None)


def make_image(app,version):
    """Header: magic,version,size,crc | flags FF | signature | sec_version | FF pad"""
    crc = zlib.crc32(app) & 0xFFFFFFFF
    head = struct.pack("<III", IMG_MAGIC, version, len(app))
    secv = struct.pack("<I", SEC_VERSION)
     # what we sign: magic|version|size|sec_version|app
    der = load_key().sign(head + secv + app, ec.ECDSA(hashes.SHA256()))
    r, s = decode_dss_signature(der)
    sig = r.to_bytes(32, "big") + s.to_bytes(32, "big")
    print("expected hash", hashlib.sha256(head + secv + app).hexdigest())
    hdr  = head + struct.pack("<I", crc)        # 0x00..0x0F
    hdr += b"\xFF" * (0x28 - len(hdr))          # flags + seq stay FF
    hdr += sig                                  # 0x28..0x67
    hdr += secv                                 # 0x68..0x6B
    hdr += b"\xFF" * (HDR_SIZE - len(hdr))
    print(f"make_image: v{version} sec{SEC_VERSION} size={len(app)} "
          f"crc={crc:08x} sig={sig[:4].hex()}...")
    atk = next((a.split("=")[1] for a in sys.argv if a.startswith("--attack=")), None)
    if atk == "byte":        # change 1 app byte AFTER signing, and fix the CRC (Phase 4 would accept!)
        app = bytearray(app); app[100] ^= 0x01; app = bytes(app)
        hdr = hdr[:12] + struct.pack("<I", zlib.crc32(app) & 0xFFFFFFFF) + hdr[16:]
    elif atk == "version":   # bump version after signing
        hdr = hdr[:4] + struct.pack("<I", 99) + hdr[8:]
    elif atk == "wrongkey":  # attacker signs with their own key
        k = ec.generate_private_key(ec.SECP256R1())
        r, s = decode_dss_signature(k.sign(head + secv + app, ec.ECDSA(hashes.SHA256())))
        hdr = hdr[:0x28] + r.to_bytes(32, "big") + s.to_bytes(32, "big") + hdr[0x68:]
    elif atk == "nosig":     # no signature at all
        hdr = hdr[:0x28] + b"\xFF" * 64 + hdr[0x68:]
    elif atk == "flags":     # pre-set confirmed = 0
        hdr = hdr[:0x10] + b"\x00\x00\x00\x00" + hdr[0x14:]
    if atk: print("ATTACK:", atk)
    nonce = os.urandom(16)                         # NEW every upload
    hdr = hdr[:0x6C] + nonce + hdr[0x7C:]          # nonce at 0x6C..0x7B
    key = open("keys/aes.key", "rb").read()
    if atk == "aeskey": key = os.urandom(16)       # attack: wrong AES key
    enc = Cipher(algorithms.AES(key), modes.CTR(nonce)).encryptor()
    app_enc = enc.update(app) + enc.finalize()
    print(f"  encrypted: nonce={nonce[:4].hex()}... app[0:8] {app[:8].hex()} -> {app_enc[:8].hex()}")
    return hdr + app_enc                           # header PLAIN, app ENCRYPTED

def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)


def wait_for(ser, marker, timeout):
    """Print board lines; return the line containing `marker`, or None."""
    end = time.time() + timeout
    while time.time() < end:
        line = ser.readline().decode(errors="replace").strip()
        if line:
            print("  <", line)
        if marker in line:
            return line
    return None


def wait_ack(ser, timeout):
    """Wait up to `timeout` s for one byte; True if ACK. Never touches ser.timeout."""
    end = time.time() + timeout
    while time.time() < end:
        b = ser.read(1)                       # returns after <= 0.1 s
        if b:
            if b == bytes([ACK]):
                return True
            print(f"  ! got {b!r} {ser.read(64)!r}")
            return False
    print("  ! timeout")
    return False

def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    downgrade = "--downgrade" in sys.argv
    if len(args) != 3:
        fail("usage: python ota.py COM4 <SlotA.bin> <SlotB.bin> [--downgrade]")
    port, bin_a, bin_b = args

    with serial.Serial(port, 115200, timeout=0.1) as ser:
        ser.reset_input_buffer()

        # 1. Ask the app to reboot into the bootloader
        print("> sending 'U'")
        ser.write(b"U")
        line = wait_for(ser, "target = slot", 5)
        if not line or not wait_for(ser, "READY", 2):
            fail("bootloader did not answer (is the app running?)")
        target = line[-1]                                   # 'A' or 'B'

        # 2. Pick the build for that slot, read its version
        path = bin_a if target == "A" else bin_b
        app = open(path, "rb").read()
        version = read_version(app)
        image = make_image(app, version)
        print(f"> slot {target}: {path}  version {version}"
              f"{'  (downgrade allowed)' if downgrade else ''}")

        # 3. START: size + flags byte (bit0 = downgrade allowed)
        ser.write(b"S" + struct.pack("<IB", len(image), 1 if downgrade else 0))
        if not wait_ack(ser, 20):
            fail("start/erase rejected")

        # 4. DATA (unchanged)
        for off in range(0, len(image), CHUNK):
            chunk = image[off:off + CHUNK]
            x = 0
            for b in chunk:
                x ^= b
            pkt = b"D" + struct.pack("<IH", off, len(chunk)) + chunk + bytes([x])
            for _ in range(5):
                ser.write(pkt)
                if wait_ack(ser, 2):
                    break
                time.sleep(0.1)
                ser.reset_input_buffer()
            else:
                fail(f"packet at offset {off} rejected 5 times")
            print(f"\r  {off + len(chunk)}/{len(image)} bytes", end="")
        print()

        # 5. END: BL checks CRC + version, writes seq, reboots
        ser.write(b"E")
        reply = b""
        end = time.time() + 15
        while time.time() < end:                            # loop, never touch ser.timeout
            reply += ser.read(64)
            if b"\n" in reply and (b"rebooting" in reply or b"REJECT" in reply):
                break
        print("  <", reply)
        if reply[:1] == bytes([ACK]):
            print("OK: update done, board reboots into the new image (TRIAL)")
            wait_for(ser, "boot slot", 3)                   # show the BL boot line
        elif b"REJECT lower" in reply:
            fail("lower version refused, run again with --downgrade")
        elif b"REJECT" in reply:
            fail("rejected by BL: " + reply.split(b"REJECT")[1].split(b"\r")[0].decode())
        else:
            fail("end rejected (CRC/size wrong?)")

if __name__ == "__main__":
    main()