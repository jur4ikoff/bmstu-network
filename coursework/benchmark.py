#!/usr/bin/env python3
"""Measure the local static server with reproducible file and connection workloads."""

import argparse
import asyncio
import errno
import hashlib
import json
import platform
import random
import resource
import socket
import subprocess
import tempfile
import time
from pathlib import Path

MIB = 1024 * 1024


def fixture(path, size_mib):
    rng = random.Random(42)
    digest = hashlib.sha256()
    with path.open("wb") as file:
        for _ in range(size_mib):
            block = rng.randbytes(MIB)
            file.write(block)
            digest.update(block)
    return digest.hexdigest()


async def open_request(port, path, *, small_buffer=False):
    loop = asyncio.get_running_loop()
    sock = socket.socket()
    sock.setblocking(False)
    if small_buffer:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
    try:
        await loop.sock_connect(sock, ("127.0.0.1", port))
        await loop.sock_sendall(sock, f"GET /{path} HTTP/1.1\r\nHost: localhost\r\n\r\n".encode())
        data = bytearray()
        while b"\r\n\r\n" not in data:
            chunk = await loop.sock_recv(sock, 4096)
            if not chunk or len(data) >= 16 * 1024:
                raise RuntimeError("Incomplete HTTP response headers")
            data.extend(chunk)
        head, body = bytes(data).split(b"\r\n\r\n", 1)
        lines = head.split(b"\r\n")
        if lines[0] != b"HTTP/1.1 200 OK":
            raise RuntimeError(lines[0].decode(errors="replace"))
        headers = dict(line.split(b": ", 1) for line in lines[1:])
        return sock, int(headers[b"Content-Length"]), body
    except BaseException:
        sock.close()
        raise


async def download(port, path, expected, *, verify=False):
    started = time.perf_counter()
    sock, length, body = await open_request(port, path)
    with sock:
        if length != expected:
            raise RuntimeError(f"Expected {expected} bytes, server announced {length}")
        count = len(body)
        digest = hashlib.sha256(body) if verify else None
        loop = asyncio.get_running_loop()
        while chunk := await loop.sock_recv(sock, 256 * 1024):
            count += len(chunk)
            if digest is not None:
                digest.update(chunk)
        if count != length:
            raise RuntimeError(f"Expected {length} bytes, received {count}")
    return time.perf_counter() - started, digest.hexdigest() if digest else None


async def measure_capacity(port, attempts):
    held = []

    async def hold():
        try:
            sock, length, _ = await asyncio.wait_for(open_request(port, "large.bin", small_buffer=True), 2)
        except TimeoutError:
            return "timed out waiting for response headers"
        except OSError as error:
            if error.errno in {errno.ENOBUFS, errno.EMFILE, errno.ENFILE, errno.ENOMEM}:
                return str(error)
            raise
        held.append(sock)
        if length != 128 * MIB:
            raise RuntimeError("Unexpected file size in the connection capacity probe")

    try:
        for offset in range(0, attempts, 64):
            batch = min(64, attempts - offset)
            results = await asyncio.gather(*(hold() for _ in range(batch)))
            if errors := sorted({result for result in results if result}):
                return len(held), offset + batch, errors
        return len(held), attempts, []
    finally:
        for sock in held:
            sock.close()


async def benchmark(port, args, expected_hash):
    elapsed, digest = await asyncio.wait_for(download(port, "large.bin", 128 * MIB, verify=True), 30)
    if digest != expected_hash:
        raise RuntimeError("The SHA-256 digest of the 128 MiB transfer does not match the file")

    started = time.perf_counter()
    flows = await asyncio.wait_for(asyncio.gather(*(
        download(port, "throughput.bin", args.file_mib * MIB) for _ in range(args.flows)
    )), 60)
    wall = time.perf_counter() - started

    capacity, attempted, reasons = await measure_capacity(port, args.probe_limit)
    return {
        "platform": platform.platform(),
        "transport": "127.0.0.1",
        "file_descriptor_soft_limit": resource.getrlimit(resource.RLIMIT_NOFILE)[0],
        "verified_file_mib": 128,
        "verified_file_sha256": digest,
        "verified_file_seconds": round(elapsed, 3),
        "simultaneous_responses": capacity,
        "capacity_probe_attempted": attempted,
        "capacity_probe_stop_reasons": reasons,
        "probe_limit": args.probe_limit,
        "throughput_file_mib_per_connection": args.file_mib,
        "throughput_wall_seconds": round(wall, 4),
        "throughput_mib_per_second": round(args.flows * args.file_mib / wall, 2),
        "per_connection_mib_per_second": [round(args.file_mib / seconds, 2) for seconds, _ in flows],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("--probe-limit", type=int, default=1088)
    parser.add_argument("--flows", type=int, default=16)
    parser.add_argument("--file-mib", type=int, default=16)
    args = parser.parse_args()
    if min(args.probe_limit, args.flows, args.file_mib) < 1:
        parser.error("Probe limit, flow count and file size must be positive")
    soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
    required = max(args.probe_limit, args.flows) + 32
    if soft != resource.RLIM_INFINITY and soft < required:
        if hard != resource.RLIM_INFINITY and hard < required:
            parser.error(f"Hard file descriptor limit is below the required {required}")
        resource.setrlimit(resource.RLIMIT_NOFILE, (required, hard))

    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        digest = fixture(root / "large.bin", 128)
        fixture(root / "throughput.bin", args.file_mib)
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        with subprocess.Popen(
            [str(args.server.resolve()), str(root), str(port), str(root / ".access.log")],
            stdout=subprocess.PIPE,
            text=True,
        ) as server:
            try:
                if not server.stdout.readline().startswith("Listening on "):
                    raise RuntimeError("Server did not start")
                result = asyncio.run(benchmark(port, args, digest))
            finally:
                if server.poll() is None:
                    server.terminate()
                try:
                    server.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    server.kill()
                    server.wait()
            if server.returncode != 0:
                raise RuntimeError(f"Server exited with status {server.returncode}")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
