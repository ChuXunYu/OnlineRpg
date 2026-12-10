#!/usr/bin/env python3
"""
OnlineRpg v2.1 Concurrency Stress & Adversarial Protocol Fuzzing Suite.
Usage:
    python3 tests/stress_and_fuzz.py --server ./build/bin/server [--label ci]
"""
import argparse
import base64
import hashlib
import os
import random
import shlex
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

GAME_PORT = 18888
WEB_PORT = 18080


def ws_handshake(sock):
    key = base64.b64encode(os.urandom(16)).decode("ascii")
    req = (
        f"GET /ws HTTP/1.1\r\n"
        f"Host: 127.0.0.1:{WEB_PORT}\r\n"
        f"Upgrade: websocket\r\n"
        f"Connection: Upgrade\r\n"
        f"Sec-WebSocket-Key: {key}\r\n"
        f"Sec-WebSocket-Version: 13\r\n\r\n"
    ).encode("ascii")
    sock.sendall(req)
    resp = b""
    while b"\r\n\r\n" not in resp:
        chunk = sock.recv(4096)
        if not chunk:
            raise RuntimeError("WS handshake EOF")
        resp += chunk
    assert b"101 Switching Protocols" in resp, f"Bad handshake: {resp!r}"
    expected = base64.b64encode(
        hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()
    ).decode("ascii")
    assert expected.encode() in resp, "Invalid Sec-WebSocket-Accept"


def ws_send(sock, text, opcode=0x1, mask=True):
    payload = text.encode("utf-8") if isinstance(text, str) else text
    b0 = 0x80 | (opcode & 0x0F)
    ln = len(payload)
    mask_bit = 0x80 if mask else 0x00
    if ln < 126:
        hdr = struct.pack("!BB", b0, mask_bit | ln)
    elif ln < 65536:
        hdr = struct.pack("!BBH", b0, mask_bit | 126, ln)
    else:
        hdr = struct.pack("!BBQ", b0, mask_bit | 127, ln)
    if mask:
        mk = os.urandom(4)
        masked = bytes(payload[i] ^ mk[i % 4] for i in range(ln))
        sock.sendall(hdr + mk + masked)
    else:
        sock.sendall(hdr + payload)


def ws_recv(sock, timeout=3.0):
    sock.settimeout(timeout)

    def recv_n(n):
        buf = b""
        while len(buf) < n:
            c = sock.recv(n - len(buf))
            if not c:
                return None
            buf += c
        return buf

    h = recv_n(2)
    if not h:
        return None, None
    opcode = h[0] & 0x0F
    ln = h[1] & 0x7F
    if ln == 126:
        e = recv_n(2)
        if not e:
            return None, None
        ln = struct.unpack("!H", e)[0]
    elif ln == 127:
        e = recv_n(8)
        if not e:
            return None, None
        ln = struct.unpack("!Q", e)[0]
    data = recv_n(ln) if ln > 0 else b""
    if data is None:
        return None, None
    return opcode, data


def run_tcp_worker(idx, errors):
    try:
        s = socket.create_connection(("127.0.0.1", GAME_PORT), timeout=20)
        s.settimeout(20)
        uname = f"tcpuser_{idx}_{random.randint(1000, 9999)}"
        cls = ["Warrior", "Mage", "Assassin", "Paladin"][idx % 4]
        s.sendall(f"C2S_REG|{uname}|Pass1234!|{cls}\n".encode())
        time.sleep(0.05)
        s.sendall(f"C2S_LOGIN|{uname}|Pass1234!\n".encode())
        time.sleep(0.08)
        s.sendall(f"C2S_CHAT|hello from tcp {idx}\n".encode())
        s.sendall(b"C2S_SHOP\n")
        s.sendall(b"C2S_RANK\n")
        s.sendall(b"C2S_PROFILE\n")
        s.sendall(b"C2S_PVE|goblin\n")
        time.sleep(0.08)
        s.sendall(b"C2S_ACTION|0|0\n")
        s.sendall(b"C2S_ACTION|1|0\n")
        if idx % 3 == 0:
            s.close()
            return
        s.sendall(b"C2S_LOGOUT\n")
        try:
            s.recv(4096)
        except socket.timeout:
            pass
        s.close()
    except Exception as e:
        errors.append(f"TCP worker {idx}: {e}")


def run_ws_worker(idx, errors):
    try:
        s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=20)
        s.settimeout(20)
        ws_handshake(s)
        uname = f"wsuser_{idx}_{random.randint(1000, 9999)}"
        cls = ["Warrior", "Mage", "Assassin", "Paladin"][idx % 4]
        ws_send(s, f"C2S_REG|{uname}|Pass1234!|{cls}")
        ws_recv(s, 20.0)
        ws_send(s, f"C2S_LOGIN|{uname}|Pass1234!")
        time.sleep(0.08)
        ws_send(s, f"C2S_CHAT|hello from ws {idx}")
        ws_send(s, "C2S_PVE|goblin")
        time.sleep(0.08)
        ws_send(s, "C2S_ACTION|0|0")
        ws_send(s, "C2S_RANK")
        if idx % 2 == 0:
            s.close()
            return
        ws_send(s, "C2S_LOGOUT")
        ws_send(s, "", opcode=0x8)
        s.close()
    except Exception as e:
        errors.append(f"WS worker {idx}: {e}")


def run_adversarial_fuzz():
    # 1. Oversized HTTP header (>20KB, no \r\n\r\n)
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    s.settimeout(3)
    s.sendall(b"GET / HTTP/1.1\r\nX-Junk: " + b"A" * 20000)
    resp = s.recv(1024)
    assert b"400 Bad Request" in resp, f"Expected 400 for oversized header, got {resp!r}"
    s.close()

    # 2. Path traversal & forbidden methods
    for req, expect in [
        (b"GET /../CMakeLists.txt HTTP/1.1\r\nHost: x\r\n\r\n", b"403"),
        (b"GET /..\\README.md HTTP/1.1\r\nHost: x\r\n\r\n", b"403"),
        (b"GET /secret.db HTTP/1.1\r\nHost: x\r\n\r\n", b"404"),
        (b"POST / HTTP/1.1\r\nHost: x\r\n\r\n", b"405"),
    ]:
        s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
        s.settimeout(3)
        s.sendall(req)
        r = s.recv(1024)
        assert expect in r, f"For {req!r}, expected {expect!r}, got {r!r}"
        s.close()

    # 3. Truncated HTTP request then EOF
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    s.sendall(b"GET /index.ht")
    s.close()

    # 4. Byte-by-byte fragmented HTTP GET /
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    s.settimeout(3)
    for b in b"GET / HTTP/1.1\r\nHost: x\r\n\r\n":
        s.sendall(bytes([b]))
    r = s.recv(4096)
    assert b"200 OK" in r, f"Fragmented GET / failed: {r[:100]!r}"
    s.close()

    # 5. WebSocket oversized frame (>64KB) -> reject cleanly
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    ws_handshake(s)
    s.sendall(struct.pack("!BBQ", 0x81, 0x80 | 127, 131072) + b"\x00\x00\x00\x00")
    time.sleep(0.05)
    s.close()

    # 6. WebSocket Ping -> Pong
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    ws_handshake(s)
    ws_send(s, b"pingtest", opcode=0x9)
    op, data = ws_recv(s, 20.0)
    assert op == 0xA and data == b"pingtest", f"Ping/Pong failed: op={op}, data={data!r}"
    ws_send(s, b"", opcode=0x8)
    s.close()

    # 7. WebSocket random garbage after upgrade
    for _ in range(5):
        s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
        ws_handshake(s)
        s.sendall(os.urandom(random.randint(1, 200)))
        s.close()

    # 8. TCP game protocol adversarial payloads
    s = socket.create_connection(("127.0.0.1", GAME_PORT), timeout=3)
    s.settimeout(3)
    payloads = [
        b"\n",
        b"|||\n",
        b"UNKNOWN_CMD|a|b|c\n",
        b"C2S_REG|admin' OR '1'='1|pass|Warrior\n",
        b"C2S_LOGIN|' UNION SELECT 1,2,3--|x\n",
        b"C2S_ACTION|-999|0\n",
        b"C2S_BUY|999999\n",
        b"C2S_CHAT|" + b"X" * 12000 + b"\n",
    ]
    for p in payloads:
        try:
            s.sendall(p)
        except OSError:
            break
    time.sleep(0.1)
    s.close()

    # 9. Post-attack health check
    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=3)
    ws_handshake(s)
    ws_send(s, "C2S_REG|survivor|GoodPass1!|Paladin")
    _, d1 = ws_recv(s, 20.0)
    assert d1 and b"S2C_RESPONSE|OK|" in d1, f"Post-fuzz register failed: {d1!r}"
    ws_send(s, "C2S_LOGIN|survivor|GoodPass1!")
    found_login = False
    for _ in range(8):
        _, d = ws_recv(s, 2.0)
        if d and b"S2C_LOGIN_OK|survivor|" in d:
            found_login = True
            break
    assert found_login, "Post-fuzz login failed"
    ws_send(s, b"", opcode=0x8)
    s.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True, help="Path to compiled server binary")
    parser.add_argument("--prefix", default="", help='Optional command prefix (e.g. "setarch x86_64 -R")')
    parser.add_argument("--label", default="default", help="Run label")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory() as tmpdir:
        db_path = os.path.join(tmpdir, f"stress_{args.label}.db")
        cmd = shlex.split(args.prefix) + [args.server, str(GAME_PORT), db_path, str(WEB_PORT)]
        print(f"=== [{args.label}] Launching: {' '.join(cmd)} ===")
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            ready = False
            for _ in range(50):
                try:
                    s = socket.create_connection(("127.0.0.1", WEB_PORT), timeout=0.2)
                    s.close()
                    ready = True
                    break
                except OSError:
                    time.sleep(0.1)
            assert ready, f"[{args.label}] Server failed to bind ports"

            errors = []
            threads = []
            for i in range(10):
                threads.append(threading.Thread(target=run_tcp_worker, args=(i, errors)))
                threads.append(threading.Thread(target=run_ws_worker, args=(i, errors)))
            for t in threads:
                t.start()
            for t in threads:
                t.join(timeout=60)
            assert not errors, f"[{args.label}] Concurrency errors: {errors}"
            print(f"[PASS] [{args.label}] 20 concurrent TCP+WS clients completed")

            run_adversarial_fuzz()
            print(f"[PASS] [{args.label}] Adversarial HTTP/WS/TCP fuzzing passed")
        finally:
            if os.name == "nt":
                proc.terminate()
            else:
                proc.send_signal(signal.SIGTERM)
            try:
                _, err = proc.communicate(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                _, err = proc.communicate()
                raise RuntimeError(f"[{args.label}] Server HUNG on shutdown!\nSTDERR:\n{err}")

        if err.strip():
            print(f"[{args.label}] STDERR:\n{err[:4000]}")
        if proc.returncode != 0 or "Sanitizer" in err or "WARNING: ThreadSanitizer" in err or "ERROR:" in err:
            raise RuntimeError(f"[{args.label}] Sanitizer or exit failure (rc={proc.returncode})")
        print(f"[PASS] [{args.label}] Clean exit (rc=0) with ZERO sanitizer errors!")


if __name__ == "__main__":
    main()
