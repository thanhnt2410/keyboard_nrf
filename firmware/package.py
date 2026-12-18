"""Verify MCUboot ECDSA signature and package the two application partitions as UF2."""
from pathlib import Path
from struct import pack, unpack_from
from hashlib import sha256
import os
from cryptography.hazmat.primitives import serialization, hashes
from cryptography.hazmat.primitives.asymmetric import ec, utils

root = Path(__file__).resolve().parent
key = Path(os.environ.get('PAD_KEY',root/'.keys/pad.pem')).with_name('public.pem')
def verify(img):
    magic, _, header, protected, size = unpack_from('<IIHHI', img)
    assert magic == 0x96f3b83d and header == 512 and len(img) <= 0x57000
    pos = header + protected + size
    digest = sha256(img[:pos]).digest()
    magic, length = unpack_from('<HH',img,pos)
    assert magic == 0x6907 and pos+length == len(img)
    pos += 4
    tags = {}
    while pos < len(img):
        tag,n = unpack_from('<HH',img,pos)
        tags[tag] = img[pos+4:pos+4+n]
        pos += n+4
    assert pos == len(img) and tags[0x10] == digest
    pub = serialization.load_pem_public_key(key.read_bytes())
    pub.verify(tags[0x22],digest,ec.ECDSA(utils.Prehashed(hashes.SHA256())))
    return pub

if __name__ == '__main__':
    boot = (root/'build-boot/zephyr/zephyr.bin').read_bytes()
    app = (root/'build/zephyr/zephyr.signed.bin').read_bytes()
    pub = verify(app)
    der = pub.public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo)
    assert der in boot and len(boot)<=0x12000
    for base,data in [(0x26000,boot),(0x38200,app[512:])]:
        sp,pc=unpack_from('<II',data)
        assert 0x20000000 < sp <= 0x20040000 and base <= pc < base+len(data) and pc&1
    # Only transmit the bootloader and signed image. The stock nice!nano
    # UF2 loader did not finalize a transfer padded through the OTA slot.
    data = boot.ljust(0x12000,b'\xff') + app
    data = data.ljust((len(data)+255)//256*256,b'\xff')
    blocks = [(0x26000+i,data[i:i+256]) for i in range(0,len(data),256)]

    out=root.parent/'release'
    out.mkdir(exist_ok=True)
    with (out/'ThanhPad.uf2').open('wb') as f:
        for i,(addr,chunk) in enumerate(blocks):
            hdr=pack('<8I',0x0a324655,0x9e5d5157,0x2000,addr,256,i,len(blocks),0xada52840)
            f.write(hdr+chunk+bytes(220)+pack('<I',0x0ab16f30))
    (out/'ThanhPad.signed.bin').write_bytes(app)
    print('Verified',len(app),'bytes, UF2 blocks',len(blocks))
