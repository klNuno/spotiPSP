"""Exercise the bounded HTTP receiver and encrypted pairing with synthetic data."""
import base64
import http.client
import json
from pathlib import Path
import socket
import subprocess
import sys
from urllib.parse import parse_qs, urlencode

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from pairing_client import pairing_form


def run(executable):
    proc = subprocess.Popen([executable], stdout=subprocess.PIPE, text=True)
    try:
        address = proc.stdout.readline().strip()
        port = int(address.rsplit(':', 1)[1])

        def request(method='GET', target='/spotify_info?action=getInfo', body=None):
            connection = http.client.HTTPConnection('127.0.0.1', port, timeout=5)
            try:
                connection.request(method, target, body)
                response = connection.getresponse()
                return response.status, json.loads(response.read())
            finally:
                connection.close()

        status, info = request()
        assert status == 200 and info['status'] == 101 and info['remoteName'] == 'spotiPSP'
        assert 1 <= len(base64.b64decode(info['publicKey'])) <= 96
        assert request(target='/other')[0] == 404
        for target in ['/spotify_info', '/spotify_info?action=%00', '/spotify_info?action=%ZZ',
                       '/spotify_info?action=getInfo&action=addUser']:
            assert request(target=target)[0] == 400

        credentials = dict(username='test+receiver', authType=1,
                           authData=base64.b64encode(bytes([0x42]) * 200).decode())
        form = pairing_form(info, credentials, private=1)
        fields = {key: values[0] for key, values in parse_qs(form.decode()).items()}
        corrupt = bytearray(base64.b64decode(fields['blob'])); corrupt[-1] ^= 1
        invalid = [b'action=addUser', b'action=addUser&userName=%', form + b'&action=addUser']
        invalid += [urlencode(dict(fields, blob=base64.b64encode(corrupt).decode())).encode()]
        for key in ['AA==', 'AQ==', '!!!!', base64.b64encode(bytes(97)).decode()]:
            invalid.append(urlencode(dict(fields, clientKey=key)).encode())
        for plain in [b'\x00\xff\x7f', b'\x00\x00\x01\x05\x02\x01\x42',
                      b'\x00\x00\x01\x01\x02\x81\x04', b'\x00\x00\x01\x01\x02\x00']:
            invalid.append(pairing_form(info, credentials, plain=plain))
        invalid.append(pairing_form(info, dict(credentials, username='x' * 30)))
        for body in invalid:
            status, reply = request('POST', '/spotify_info', body)
            assert status == 400 and reply['status'] == 102

        def raw(data, *, fragment=False):
            with socket.create_connection(('127.0.0.1', port), timeout=5) as client:
                if fragment:
                    for byte in data:
                        client.sendall(bytes([byte]))
                else:
                    client.sendall(data)
                reply = b''
                while True:
                    chunk = client.recv(4096)
                    if not chunk:
                        return reply
                    reply += chunk

        assert raw(b'GET /spotify_info?action=getInfo HTTP/1.1\r\nHost: test\r\n\r\n', fragment=True).startswith(b'HTTP/1.1 200')
        assert raw(b'POST /spotify_info HTTP/1.1\r\nContent-Length: 999999\r\n\r\n').startswith(b'HTTP/1.1 413')
        assert raw(b'POST /spotify_info HTTP/1.1\r\nContent-Length: 0\r\nContent-Length: 0\r\n\r\n').startswith(b'HTTP/1.1 400')
        assert raw(b'POST /spotify_info HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n').startswith(b'HTTP/1.1 400')
        assert raw(b'GET / HTTP/1.1\r\nHost: ' + b'x' * 4200 + b'\r\n\r\n').startswith(b'HTTP/1.1 413')
        with socket.create_connection(('127.0.0.1', port), timeout=6) as client:
            client.sendall(b'GET /')
            assert client.recv(1) == b''
        assert request()[0] == 200
        status, reply = request('POST', '/spotify_info', form)
        assert status == 200 and reply['status'] == 101
        assert proc.wait(timeout=5) == 0
        print(proc.stdout.read().strip())
        print('PASS pairing HTTP: malformed requests, MAC rejection, fragmentation, limits, idle timeout')
    finally:
        if proc.poll() is None:
            proc.terminate(); proc.wait(timeout=5)


if __name__ == '__main__':
    run(sys.argv[1])
