"""Offline: the program accepts a server signed by its root store, and refuses
an unknown authority, another name and an expired certificate. A connection is
kept for the next request, but not across a loss of the Wi-Fi.

    PPSSPP_HEADLESS=... python3 tools/check_tls.py        (needs a dev build and openssl)
"""
import http.server
import re
import shutil
import ssl
import subprocess
import tempfile
import threading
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
        self.send_response(200)
        self.send_header('Content-Length', '5')
        self.end_headers()
        self.wfile.write(b'hello')

    def log_message(self, *_):
        pass


def main():
    app = ROOT / 'build/run-tls'
    shutil.rmtree(app, ignore_errors=True)
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        names, ports = certificates(folder), {}
        for name in names:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(folder / f'{name}.pem', folder / f'{name}.key')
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
        urls = '\n'.join([*(f'https://localhost:{ports[n]}/{n}' for n in names), good, good, 'wifi-off', good])
        game = psp.run(eboot, app, 8, flags=[f'fetch={urls}\n', 'ui-demo=library'], timeout=30, realtime=True, network=True)
    log = (game / 'spotipsp.log').read_text()
    print('\n'.join(line for line in log.splitlines() if re.search('certificates|fetch|transport|HTTP|wifi', line)))
    status = re.findall(r'fetch \S+/(\w+) status=(\d+)', log)
    assert status == [('good', '200'), ('unknown', '0'), ('wrongname', '0'), ('expired', '0')] + [('good', '200')] * 3, status
    assert 'wifi-off lost=1 joined=1' in log, 'the Wi-Fi is joined again'
    assert clients[-3] == clients[-2] != clients[-1], f'one connection kept, a new one after the Wi-Fi came back: {clients}'
    print('PASS TLS: known root accepted; unknown authority, wrong name and expired certificate refused; new connection after a Wi-Fi loss')


if __name__ == '__main__':
    main()
