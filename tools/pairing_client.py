"""Test-side Spotify Connect controller; never prints credential material."""
import base64
import hashlib
import hmac
import secrets
from urllib.parse import urlencode

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

PRIME = int(
    'FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA6'
    '3B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C'
    '245E485B576625E7EC6F44C42E9A63A3620FFFFFFFFFFFFFFFF', 16)


def integer(value):
    if not 0 <= value < 16384:
        raise ValueError('Test blob integer out of range')
    return bytes([value]) if value < 128 else bytes([(value & 127) | 128, value >> 7])


def pairing_form(info, credentials, *, plain=None, private=None):
    """Build addUser independently from the C++ decoder using test credentials."""
    user = credentials['username']
    auth = base64.b64decode(credentials['authData'], validate=True)
    if plain is None:
        plain = b'\x00\x00\x01' + integer(credentials['authType']) + b'\x02' + integer(len(auth)) + auth
    padded = bytearray(plain + bytes((-len(plain)) % 16))
    for i in range(16, len(padded)):
        padded[i] ^= padded[i - 16]
    secret = hashlib.sha1(info['deviceID'].encode()).digest()
    base_key = hashlib.pbkdf2_hmac('sha1', secret, user.encode(), 256, 20)
    key = hashlib.sha1(base_key).digest() + (20).to_bytes(4, 'big')
    encrypt = Cipher(algorithms.AES(key), modes.ECB()).encryptor()
    inner = base64.b64encode(encrypt.update(bytes(padded)) + encrypt.finalize())

    private = private or int.from_bytes(secrets.token_bytes(95), 'big')
    public = pow(2, private, PRIME)
    peer = int.from_bytes(base64.b64decode(info['publicKey'], validate=True), 'big')
    shared = pow(peer, private, PRIME)
    shared_bytes = shared.to_bytes((shared.bit_length() + 7) // 8, 'big')
    base = hashlib.sha1(shared_bytes).digest()[:16]
    checksum_key = hmac.digest(base, b'checksum', 'sha1')
    encryption_key = hmac.digest(base, b'encryption', 'sha1')[:16]
    iv = secrets.token_bytes(16)
    encrypt = Cipher(algorithms.AES(encryption_key), modes.CTR(iv)).encryptor()
    cipher = encrypt.update(inner) + encrypt.finalize()
    blob = iv + cipher + hmac.digest(checksum_key, cipher, 'sha1')
    return urlencode(dict(action='addUser', userName=user,
                          clientKey=base64.b64encode(public.to_bytes((public.bit_length() + 7) // 8, 'big')).decode(),
                          blob=base64.b64encode(blob).decode())).encode()
