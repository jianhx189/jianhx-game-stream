#!/usr/bin/env python3
"""MiniStream IPv4 STUN discovery and an external check of the two mslink ports."""

import argparse
import ipaddress
import json
import secrets
import socket
import ssl
import struct
import threading
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from socketserver import ThreadingMixIn


STUN_COOKIE = 0x2112A442
PROBE_PREFIX = b"MSLINK-CHECK-V1"
TCP_HELLO = struct.pack("<IHH", 4, 1, 0)
CHECK_INTERVAL = 4


def global_ipv4(text):
    address = ipaddress.IPv4Address(text)
    return address.is_global and not (address.is_multicast or address.is_reserved)


def stun_response(request, peer):
    if len(request) < 20:
        return None
    kind, length, cookie = struct.unpack_from("!HHI", request)
    if kind != 1 or cookie != STUN_COOKIE or length != len(request) - 20 or length % 4:
        return None
    address, port = peer
    mapped = int(ipaddress.IPv4Address(address)) ^ cookie
    xor_address = struct.pack("!HHBBHI", 0x0020, 8, 0, 1, port ^ (cookie >> 16), mapped)
    return struct.pack("!HHI", 0x0101, len(xor_address), cookie) + request[8:20] + xor_address


def serve_stun(sock):
    while True:
        request, peer = sock.recvfrom(1024)
        if not global_ipv4(peer[0]):
            continue
        response = stun_response(request, peer)
        if response:
            sock.sendto(response, peer)


def check_tcp(address, port):
    try:
        with socket.create_connection((address, port), timeout=1.6) as peer:
            deadline = time.monotonic() + 1.6
            greeting = bytearray()
            while len(greeting) < 12:
                peer.settimeout(max(0, deadline - time.monotonic()))
                chunk = peer.recv(12 - len(greeting))
                if not chunk:
                    return False
                greeting.extend(chunk)
            return greeting[:8] == TCP_HELLO and greeting[8:] != bytes(4)
    except OSError:
        return False


def check_udp(address, port):
    nonce = secrets.token_bytes(16)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
        peer.settimeout(0.55)
        peer.connect((address, port))
        for _ in range(3):
            try:
                peer.send(PROBE_PREFIX + b"\x00" + nonce)
                if peer.recv(64) == PROBE_PREFIX + b"\x01" + nonce:
                    return True
            except OSError:
                continue
    return False


class ProbeHandler(BaseHTTPRequestHandler):
    def log_request(self, code="-", size="-"):
        pass

    def send_json(self, status, body):
        payload = json.dumps(body, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self):
        if self.path != "/v1/ip":
            self.send_json(404, {})
            return
        self.send_json(200, {"ip": self.client_address[0]})

    def do_POST(self):
        if self.path != "/v1/check":
            self.send_json(404, {})
            return
        address = self.client_address[0]
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 128 or self.headers.get("Transfer-Encoding"):
                raise ValueError()
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict):
                raise ValueError()
            tcp, udp = data.get("tcp"), data.get("udp")
            if not all(type(port) is int and 1 <= port <= 65535 for port in (tcp, udp)):
                raise ValueError()
        except ValueError:
            self.send_json(400, {})
            return
        # Never probe a caller-supplied target, including when the caller uses a proxy.
        if data.get("ip") != address or not global_ipv4(address):
            self.send_json(409, {"ip": address})
            return
        if not self.server.permit_check(address):
            self.send_json(429, {})
            return
        self.send_json(200, {"ip": address, "tcp": check_tcp(address, tcp), "udp": check_udp(address, udp)})


class ProbeServer(ThreadingMixIn, HTTPServer):
    daemon_threads = True
    request_queue_size = 16

    def __init__(self, address, tls):
        self.tls = tls
        self.slots = threading.BoundedSemaphore(16)
        self.check_lock = threading.Lock()
        self.last_checks = {}
        super().__init__(address, ProbeHandler)

    def permit_check(self, address):
        now = time.monotonic()
        with self.check_lock:
            self.last_checks = {ip: when for ip, when in self.last_checks.items() if now - when < CHECK_INTERVAL}
            if address in self.last_checks:
                return False
            self.last_checks[address] = now
            return True

    def process_request(self, request, address):
        if not self.slots.acquire(blocking=False):
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, address)
        except BaseException:
            self.slots.release()
            raise

    def process_request_thread(self, request, address):
        try:
            request.settimeout(4)
            with self.tls.wrap_socket(request, server_side=True) as secure:
                super().process_request_thread(secure, address)
        except OSError:
            request.close()
        finally:
            self.slots.release()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--stun-port", default=3478, type=int)
    parser.add_argument("--https-port", default=8443, type=int)
    parser.add_argument("--cert", required=True)
    parser.add_argument("--key", required=True)
    args = parser.parse_args()
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(args.cert, args.key)
    with ProbeServer((args.bind, args.https_port), tls) as server, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as stun:
        stun.bind((args.bind, args.stun_port))
        threading.Thread(target=serve_stun, args=(stun,), daemon=True).start()
        server.serve_forever()


if __name__ == "__main__":
    main()
