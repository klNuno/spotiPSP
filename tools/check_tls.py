"""Offline: the program accepts a server signed by its root store, and refuses
an unknown authority, another name and an expired certificate. A connection is
kept for the next request, but not across a loss of the Wi-Fi. Requests nobody
answers leave the processor to the threads that receive. The link cspot reads
waits for a late answer, and a websocket stays open. All that with firmware
sockets numbered past 64. A host seen before resumes its session, a refusal
says how long to wait, and a redirect is read without being followed.

    PPSSPP_HEADLESS=... python3 tools/check_tls.py        (needs a dev build and openssl)
"""
import base64
import hashlib
import http.server
import re
import shutil
import socket
import ssl
import subprocess
import struct
import tempfile
import threading
import time
from pathlib import Path

import psp

ROOT = Path(__file__).resolve().parents[1]


def certificates(folder):
    def openssl(*args):
        subprocess.run(['openssl', *map(str, args)], check=True, capture_output=True, cwd=folder)
    for ca in 'known', 'stranger':
        openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', f'{ca}.key', '-out', f'{ca}.pem', '-days', 30, '-subj', f'/CN={ca}')
    for name, ca, host, days in (('good', 'known', 'localhost', 30), ('unknown', 'stranger', 'localhost', 30),
                                 ('wrongname', 'known', 'other.example', 30), ('expired', 'known', 'localhost', -1)):
        openssl('req', '-newkey', 'rsa:2048', '-nodes', '-keyout', f'{name}.key', '-out', f'{name}.csr', '-subj', f'/CN={host}')
        (folder / 'san').write_text(f'subjectAltName=DNS:{host}\n')
        dates = ['-days', days] if days > 0 else ['-not_before', '20200101000000Z', '-not_after', '20200201000000Z']
        openssl('x509', '-req', '-in', f'{name}.csr', '-CA', f'{ca}.pem', '-CAkey', f'{ca}.key', '-CAcreateserial', '-extfile', 'san', '-out', f'{name}.pem', *dates)
    return 'good', 'unknown', 'wrongname', 'expired'


clients = []


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def do_GET(self):
        clients.append(self.client_address[1])
        self.send_response({'/busy': 429, '/moved': 302}.get(self.path, 200))
        self.send_header('Retry-After', '7')
        self.send_header('Location', '/there')
        self.send_header('Content-Length', '5')
        self.end_headers()
        if self.command == 'GET':
            self.wfile.write(b'hello')

    do_HEAD = do_GET

    def log_message(self, *_):
        pass


def answer_late(server):
    client = server.accept()[0]
    time.sleep(4)
    client.sendall(struct.pack('>I', 12) + b'answered')
    time.sleep(2)


def talk(server, context):
    client, request = context.wrap_socket(server.accept()[0], server_side=True), b''
    while b'\r\n\r\n' not in request:
        request += client.recv(4096)
    key = re.search(rb'Sec-WebSocket-Key: (\S+)', request)[1] + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11'
    client.sendall(b'HTTP/1.1 101 Switching Protocols\r\nSec-WebSocket-Accept: ' + base64.b64encode(hashlib.sha1(key).digest()) + b'\r\n\r\n')
    # A short message, a cluster of 200 KB, a ping, then silence.
    client.sendall(b'\x81\x05hello' + b'\x81\x7f' + struct.pack('>Q', 200000) + b'x' * 200000 + b'\x89\x02hi')
    time.sleep(20)


def main():
    app = ROOT / 'build/run-tls'
    shutil.rmtree(app, ignore_errors=True)
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        names, ports, contexts = certificates(folder), {}, {}
        for name in names:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(folder / f'{name}.pem', folder / f'{name}.key')
            contexts[name] = context
            server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
            server.handle_error = lambda *_: None
            server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            ports[name] = server.server_port
        eboot = app / 'in/EBOOT.PBP'
        eboot.parent.mkdir(parents=True)
        shutil.copy2(ROOT / 'build/dev/EBOOT.PBP', eboot)
        shutil.copytree(ROOT / 'assets', eboot.parent / 'assets')
        with open(eboot.parent / 'assets/cacert.pem', 'a') as store:
            store.write('\n' + (folder / 'known.pem').read_text())
        good = f'https://localhost:{ports["good"]}/good'
        silent, late, web = (socket.create_server(('127.0.0.1', 0), backlog=16) for _ in range(3))
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(folder / 'good.pem', folder / 'good.key')
        threading.Thread(target=answer_late, args=(late,), daemon=True).start()
        threading.Thread(target=talk, args=(web, context), daemon=True).start()
        site = good.removesuffix('/good')
        urls = '\n'.join(['ids 130', *(f'https://localhost:{ports[n]}/{n}' for n in names), good, good, 'wifi-off', good,
                          f'{site}/busy', f'redirect {site}/moved', f'redirect {site}/good',
                          f'waits 3 https://127.0.0.1:{silent.getsockname()[1]}/',
                          f'link 127.0.0.1:{late.getsockname()[1]}', 'noise', 'errno', f'socket localhost:{web.getsockname()[1]}'])
        game = psp.run(eboot, app, 34, flags=[f'fetch={urls}\n', 'ui-demo=library'], timeout=60, realtime=True, network=True)
        resumed = contexts['good'].session_stats()['hits']
    log = (game / 'spotipsp.log').read_text()
    print('\n'.join(line for line in log.splitlines() if re.search('certificates|fetch|waits|link|socket|errno|transport|HTTP|wifi|handshake|ids|redirect|name|network', line)))
    status = re.findall(r'fetch \S+/(\w+) status=(\d+)', log)
    assert status == [('good', '200'), ('unknown', '0'), ('wrongname', '0'), ('expired', '0')] + [('good', '200')] * 3 + [('busy', '429')], status
    assert 'wifi-off lost=1 joined=1' in log, 'the Wi-Fi is joined again'
    assert clients[1] == clients[2] != clients[3], f'one connection kept, a new one after the Wi-Fi came back: {clients}'
    assert int(re.search(r'ids up to (\d+)', log)[1]) >= 128, 'sockets the SDK could not wait for'
    # The four certificates and the websocket's server are new, the one after the Wi-Fi loss is not.
    assert resumed == 1 and re.findall(r'handshake resumed=(\d)', log)[-1] == '1', f'a known host resumes its session: {resumed}'
    assert re.findall(r'fetch \S+ status=\d+ .*retry_after=(\d+)', log) == ['0'] * 7 + ['7'], 'only a refusal says how long to wait'
    assert f"redirect to '{site}/there'" in log and "redirect to ''" in log, 'a redirect is read, not followed'
    assert re.findall(r'clock_wrong=(\d)', log) == ['0', '0', '0', '1', '0', '0', '0', '0'], 'only refused dates blame the clock'
    left = int(re.search(r'waits 3 leave=(\d+)%', log)[1])
    assert left >= 90, f'three requests that wait leave {left} % of the processor'
    assert 'link bytes=12' in log, 'the link waits for a late answer'
    assert 'errno mine=1' in log, 'errno belongs to each thread'
    assert 'socket open=1 messages=2 seconds=8 end=mine' in log, 'the websocket stays open'
    print('PASS TLS: known root accepted; unknown authority, wrong name and expired certificate refused; new connection after a Wi-Fi loss; quiet waits; late answer; websocket; high socket numbers; resumed session; Retry-After; redirect; dates')


if __name__ == '__main__':
    main()
