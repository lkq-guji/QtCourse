"""Run protocol checks against the built Qt desktop server."""
import collections
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys
import time


def encode(**packet):
    return json.dumps(packet, ensure_ascii=False).encode("utf-8") + b"\n"


class Peer:
    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), timeout=3)
        self.stream = self.socket.makefile("rb")

    def read(self):
        line = self.stream.readline()
        if not line:
            raise EOFError("server closed the connection")
        return json.loads(line)

    def send(self, **packet):
        self.socket.sendall(encode(**packet))

    def login(self, name):
        self.send(type="login", name=name)
        assert self.read() == {"type": "login_ok"}

    def expect_users(self, *names):
        assert self.read() == {"type": "users", "users": list(names)}

    def close(self, abort=False):
        if abort:
            linger = struct.pack("HH" if sys.platform == "win32" else "ii", 1, 0)
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, linger)
        self.stream.close()
        self.socket.close()


def start(binary, port):
    process = subprocess.Popen([str(binary), "--port", str(port)])
    try:
        for _ in range(60):
            assert process.poll() is None, "server exited while starting"
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                    return process
            except OSError:
                time.sleep(0.05)
        raise TimeoutError("server did not begin listening")
    except BaseException:
        process.kill()
        process.wait()
        raise


def check(binary):
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        port = listener.getsockname()[1]

    server = start(binary, port)
    peers = []
    try:
        a, b, c = (Peer(port) for _ in range(3))
        peers.extend((a, b, c))
        a.login("A")
        a.expect_users("A")
        b.login("B")
        a.expect_users("A", "B")
        b.expect_users("A", "B")
        c.login("C")
        for peer in peers:
            peer.expect_users("A", "B", "C")
        print("PASS 3 clients received identical roster", flush=True)

        first = encode(type="message", text="中文广播", to="")
        split = first.index("中".encode("utf-8")) + 1
        a.socket.sendall(first[:split])
        time.sleep(0.05)
        burst = [f"batch {index:02}" for index in range(40)]
        a.socket.sendall(first[split:] + b"".join(encode(type="message", text=s, to="") for s in burst))
        expected = collections.Counter(["中文广播", *burst])
        for peer in peers:
            messages = [peer.read() for _ in range(len(expected))]
            assert all(m["type"] == "message" and m["from"] == "A" and not m["to"] for m in messages)
            assert collections.Counter(m["text"] for m in messages) == expected
        print("PASS 41 broadcasts per client with no omissions or duplicates, split UTF-8 and batched frames", flush=True)

        a.send(type="message", text="secret", to="B")
        a.send(type="message", text="public marker", to="")
        for peer in (a, b):
            private = peer.read()
            assert private["type"] == "message" and private["to"] == "B" and private["text"] == "secret"
        for peer in peers:
            assert peer.read()["text"] == "public marker"
        print("PASS private message visible to sender and recipient only", flush=True)

        a.socket.shutdown(socket.SHUT_WR)
        b.expect_users("B", "C")
        c.expect_users("B", "C")
        c.close(abort=True)
        b.expect_users("B")
        b.send(type="message", text="still online", to="")
        assert b.read()["text"] == "still online"
        print("PASS normal exit and abrupt reset both update roster; remaining peers can send", flush=True)

        server.terminate()
        server.wait(timeout=5)
        try:
            b.read()
        except (EOFError, ConnectionResetError):
            pass
        else:
            raise AssertionError("client did not observe the shutdown")
        server = start(binary, port)
        rejoined = Peer(port)
        peers.append(rejoined)
        rejoined.login("B")
        rejoined.expect_users("B")
        print("PASS server process restart and client rejoin on same port", flush=True)
    finally:
        for peer in peers:
            peer.close()
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=5)


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(strict=True))
