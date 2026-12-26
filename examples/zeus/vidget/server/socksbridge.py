# Local HTTP proxy that dials out through a SOCKS5 server.
#
# aria2c and ffmpeg speak HTTP proxies, not SOCKS. Vidget points them here,
# and this process opens each target through the user's SOCKS5 endpoint
# (a VPN app's local port). DNS is resolved by that SOCKS server.
#
#   python3 socksbridge.py HOST PORT PORTFILE
#   VG_SOCKS_USER / VG_SOCKS_PASS   optional username auth
#
# Writes the chosen listen port to PORTFILE, then serves on 127.0.0.1.

import os
import select
import socket
import sys
import threading

def recvall(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            break
        buf += chunk
    return buf

def socks_open(host, port):
    sh = sys.argv[1]
    sp = int(sys.argv[2])
    user = os.environ.get("VG_SOCKS_USER", "")
    pw = os.environ.get("VG_SOCKS_PASS", "")
    remote = socket.create_connection((sh, sp), 20)
    if user:
        remote.sendall(b"\x05\x01\x02")
        method = recvall(remote, 2)
        if len(method) < 2 or method[1] != 2:
            raise OSError("socks method")
        ub = user.encode()
        pb = pw.encode()
        remote.sendall(bytes([1, len(ub)]) + ub + bytes([len(pb)]) + pb)
        auth = recvall(remote, 2)
        if len(auth) < 2 or auth[1] != 0:
            raise OSError("socks auth")
    else:
        remote.sendall(b"\x05\x01\x00")
        method = recvall(remote, 2)
        if len(method) < 2 or method[1] != 0:
            raise OSError("socks method")
    hb = host.encode()
    req = b"\x05\x01\x00\x03" + bytes([len(hb)]) + hb + int(port).to_bytes(2, "big")
    remote.sendall(req)
    reply = recvall(remote, 4)
    if len(reply) < 4 or reply[1] != 0:
        raise OSError("socks connect")
    if reply[3] == 1:
        recvall(remote, 6)
    elif reply[3] == 4:
        recvall(remote, 18)
    elif reply[3] == 3:
        n = recvall(remote, 1)
        if n:
            recvall(remote, n[0] + 2)
    return remote

def relay(left, right):
    try:
        while True:
            ready, _, _ = select.select([left, right], [], [], 120)
            if not ready:
                return
            for conn in ready:
                data = conn.recv(65536)
                if not data:
                    return
                other = right if conn is left else left
                other.sendall(data)
    except OSError:
        return
    finally:
        for conn in (left, right):
            try:
                conn.close()
            except OSError:
                pass

def split_host(target):
    if target.startswith("http://"):
        rest = target[7:]
        slash = rest.find("/")
        auth = rest if slash < 0 else rest[:slash]
        path = "/" if slash < 0 else rest[slash:]
        if "@" in auth:
            auth = auth.split("@", 1)[1]
        if ":" in auth:
            host, port_s = auth.rsplit(":", 1)
            return host, int(port_s), path
        return auth, 80, path
    host = target
    port = 80
    if target.startswith("[") and "]" in target:
        host = target[1:target.index("]")]
        tail = target[target.index("]") + 1:]
        if tail.startswith(":"):
            port = int(tail[1:])
        return host, port, target
    if ":" in target:
        host, port_s = target.rsplit(":", 1)
        port = int(port_s)
    return host, port, target

def handle(conn):
    try:
        conn.settimeout(30)
        data = b""
        while b"\r\n\r\n" not in data and len(data) < 131072:
            chunk = conn.recv(4096)
            if not chunk:
                return
            data += chunk
        head, _, rest = data.partition(b"\r\n\r\n")
        text = head.decode("latin1", "replace")
        bits = text.split("\r\n", 1)[0].split(" ")
        if len(bits) < 2:
            return
        method, target = bits[0], bits[1]
        host, port, path = split_host(target)
        remote = socks_open(host, port)
        if method == "CONNECT":
            conn.sendall(b"HTTP/1.1 200 Connection Established\r\n\r\n")
            conn.settimeout(None)
            remote.settimeout(None)
            if rest:
                remote.sendall(rest)
            relay(conn, remote)
            return
        first, _, tail = text.partition("\r\n")
        parts = first.split(" ")
        if len(parts) >= 3 and parts[1].startswith("http://"):
            first = parts[0] + " " + path + " " + parts[2]
        remote.sendall((first + "\r\n" + tail + "\r\n\r\n").encode("latin1", "replace") + rest)
        conn.settimeout(None)
        remote.settimeout(None)
        relay(conn, remote)
    except OSError:
        try:
            conn.sendall(b"HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\n\r\n")
        except OSError:
            pass
        try:
            conn.close()
        except OSError:
            pass

def main():
    portfile = sys.argv[3]
    server = socket.socket()
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(("127.0.0.1", 0))
    server.listen(64)
    port = server.getsockname()[1]
    with open(portfile, "w") as port_out:
        port_out.write(str(port))
        port_out.flush()
    while True:
        conn, _ = server.accept()
        threading.Thread(target=handle, args=(conn,), daemon=True).start()

if __name__ == "__main__":
    main()
