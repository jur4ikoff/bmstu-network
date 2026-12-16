#!/usr/bin/env python3
"""Measure the local static server with reproducible file and connection workloads."""

import argparse
import asyncio
from concurrent.futures import ProcessPoolExecutor
from contextlib import nullcontext
import errno
import hashlib
import json
import os
import platform
import random
import resource
import socket
from statistics import median
import subprocess
import tempfile
import time
from pathlib import Path

MIB = 1024 * 1024
RPS_FILE_BYTES = 4096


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
        request_started = time.perf_counter()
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
        return sock, int(headers[b"Content-Length"]), body, request_started
    except BaseException:
        sock.close()
        raise


async def download(port, path, expected, *, verify=False, request_timing=False):
    started = time.perf_counter()
    sock, length, body, request_started = await open_request(port, path)
    with sock:
        received = time.perf_counter()
        if length != expected:
            raise RuntimeError(f"Expected {expected} bytes, server announced {length}")
        count = len(body)
        digest = hashlib.sha256(body) if verify else None
        loop = asyncio.get_running_loop()
        while chunk := await loop.sock_recv(sock, 256 * 1024):
            received = time.perf_counter()
            count += len(chunk)
            if digest is not None:
                digest.update(chunk)
        if count != length:
            raise RuntimeError(f"Expected {length} bytes, received {count}")
    if request_timing:
        return request_started, received
    return time.perf_counter() - started, digest.hexdigest() if digest else None


async def measure_capacity(port, attempts):
    held = []

    async def hold():
        try:
            sock, length, _, _ = await asyncio.wait_for(open_request(port, "large.bin", small_buffer=True), 2)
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


async def download_group(port, size, connections):
    return await asyncio.wait_for(asyncio.gather(*(
        download(port, "throughput.bin", size, request_timing=True)
        for _ in range(connections)
    )), 60)


def run_download_group(port, size, connections):
    return asyncio.run(download_group(port, size, connections))


async def sweep_group(port, size, connections, clients, pool):
    if pool is None:
        return await download_group(port, size, connections)

    processes = min(clients, connections)
    per_process, remainder = divmod(connections, processes)
    loop = asyncio.get_running_loop()
    groups = await asyncio.gather(*(
        loop.run_in_executor(pool, run_download_group, port, size, per_process + (i < remainder))
        for i in range(processes)
    ))
    return [timing for group in groups for timing in group]


async def measure_sweep(port, args, pool):
    size = args.file_mib * MIB
    await sweep_group(port, size, min(args.clients, max(args.sweep)), args.clients, pool)
    points = []
    for connections in sorted(args.sweep):
        individual_speeds = []
        aggregate_speeds = []
        for _ in range(args.repeats):
            timings = await sweep_group(port, size, connections, args.clients, pool)
            first_request = min(start for start, _ in timings)
            last_response = max(end for _, end in timings)
            aggregate_speeds.append(connections * args.file_mib / (last_response - first_request))
            individual_speeds.extend(args.file_mib / (end - start) for start, end in timings)
        points.append({
            "connections": connections,
            "per_connection_median_mib_per_second": median(individual_speeds),
            "aggregate_mib_per_second": aggregate_speeds,
        })
    return points


def run_server(args, root, workload, workers=None):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    log = str(root / ".access.log")
    executable = str(args.server.resolve())
    if workers is None and args.worker_connections is None:
        command = [executable, str(root), str(port), log]
    else:
        command = [executable, "--root", str(root), "--port", str(port), "--log", log]
        if workers is not None:
            command.extend(["--workers", str(workers)])
        if args.worker_connections is not None:
            command.extend(["--worker-connections", str(args.worker_connections)])
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True) as server:
        try:
            if not server.stdout.readline().startswith("Listening on "):
                raise RuntimeError("Server did not start")
            result = asyncio.run(workload(port))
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
    return result


async def measure_rps(port, args, connections):
    result = subprocess.run(
        [str(args.rps_client.resolve()), "-url", f"http://127.0.0.1:{port}/rps.bin",
         "-connections", str(connections), "-requests", str(args.requests), "-bytes", str(RPS_FILE_BYTES)],
        env=dict(os.environ, GOMAXPROCS="4"), text=True, capture_output=True, check=True, timeout=90,
    )
    run = json.loads(result.stdout)
    if run["completed"] + run["failed"] != args.requests or run["seconds"] <= 0:
        raise RuntimeError("The request-rate client reported invalid results")
    return run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("--probe-limit", type=int, default=1088)
    parser.add_argument("--flows", type=int, default=16)
    parser.add_argument("--file-mib", type=int, help="Defaults to 8 for a sweep or 16 otherwise")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--sweep", type=int, nargs="+", metavar="CONNECTIONS",
                      help="Measure file throughput at each specified connection count")
    mode.add_argument("--capacity-sweep", action="store_true",
                      help="Measure simultaneous responses for each server worker count")
    mode.add_argument("--rps-sweep", type=int, nargs="+", metavar="CONNECTIONS",
                      help="Measure requests per second at each concurrency")
    parser.add_argument("--rps-client", type=Path, help="Compiled research/rps_client.go")
    parser.add_argument("--requests", type=int, default=1500, help="Total requests per RPS run")
    parser.add_argument("--repeats", type=int, default=3, help="Runs per sweep point")
    parser.add_argument("--workers", type=int, nargs="+", metavar="COUNT",
                        help="Worker counts for a sweep (default: 4)")
    parser.add_argument("--clients", type=int, default=1, help="Client processes for a sweep")
    parser.add_argument("--worker-connections", type=int, help="Connection limit per server worker")
    args = parser.parse_args()
    if args.file_mib is None:
        args.file_mib = 8 if args.sweep else 16
    if min(args.probe_limit, args.flows, args.file_mib, args.repeats, args.clients, *(args.sweep or [])) < 1:
        parser.error("Probe limit, flow counts, file size, repeats and client count must be positive")
    if args.clients > 1 and not args.sweep:
        parser.error("--clients requires --sweep")
    if args.worker_connections is not None and args.worker_connections < 1:
        parser.error("--worker-connections must be positive")
    if args.sweep and len(set(args.sweep)) != len(args.sweep):
        parser.error("Sweep connection counts must be distinct")
    if args.rps_sweep:
        if args.rps_client is None:
            parser.error("--rps-sweep requires --rps-client")
        if min(args.rps_sweep) < 1 or max(args.rps_sweep) > args.requests:
            parser.error("RPS concurrency must be between 1 and the number of requests")
        if len(set(args.rps_sweep)) != len(args.rps_sweep):
            parser.error("RPS concurrency values must be distinct")
    if args.workers:
        if not (args.sweep or args.capacity_sweep or args.rps_sweep):
            parser.error("--workers requires a sweep")
        if min(args.workers) < 1 or len(set(args.workers)) != len(args.workers):
            parser.error("Worker counts must be distinct and positive")
    soft, hard = resource.getrlimit(resource.RLIMIT_NOFILE)
    required = max(args.sweep or args.rps_sweep or [args.probe_limit, args.flows]) + 32
    if args.worker_connections is not None:
        required = max(required, 2 * args.worker_connections + 16)
    if soft != resource.RLIM_INFINITY and soft < required:
        if hard != resource.RLIM_INFINITY and hard < required:
            parser.error(f"Hard file descriptor limit is below the required {required}")
        resource.setrlimit(resource.RLIMIT_NOFILE, (required, hard))

    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        if args.sweep:
            fixture(root / "throughput.bin", args.file_mib)
            series = []
            processes = min(args.clients, max(args.sweep))
            with (ProcessPoolExecutor(max_workers=processes) if processes > 1 else nullcontext()) as pool:
                for workers in sorted(args.workers or [4]):
                    points = run_server(args, root, lambda port: measure_sweep(port, args, pool), workers)
                    series.append({"workers": workers, "points": points})
            result = {
                "platform": platform.platform(),
                "transport": "127.0.0.1",
                "throughput_file_mib_per_connection": args.file_mib,
                "repeats": args.repeats,
                "client_processes": processes,
                "worker_connections": args.worker_connections or 256,
                "throughput_series": series,
            }
        elif args.rps_sweep:
            (root / "rps.bin").write_bytes(bytes(RPS_FILE_BYTES))
            series = []
            for workers in sorted(args.workers or [4]):
                points = []
                for connections in sorted(args.rps_sweep):
                    runs = [
                        run_server(args, root, lambda port: measure_rps(port, args, connections), workers)
                        for _ in range(args.repeats)
                    ]
                    points.append({"connections": connections, "runs": runs})
                series.append({"workers": workers, "points": points})
            result = {
                "platform": platform.platform(),
                "transport": "127.0.0.1",
                "file_bytes": RPS_FILE_BYTES,
                "requests": args.requests,
                "worker_connections": args.worker_connections or 256,
                "rps_series": series,
            }
        elif args.capacity_sweep:
            fixture(root / "large.bin", 128)
            series = []
            for workers in sorted(args.workers or [4]):
                runs = []
                for _ in range(args.repeats):
                    responses, attempts, reasons = run_server(
                        args, root, lambda port: measure_capacity(port, args.probe_limit), workers,
                    )
                    runs.append({"responses": responses, "attempts": attempts, "stop_reasons": reasons})
                series.append({"workers": workers, "runs": runs})
            result = {
                "platform": platform.platform(),
                "transport": "127.0.0.1",
                "file_mib": 128,
                "probe_limit": args.probe_limit,
                "worker_connections": args.worker_connections or 256,
                "capacity_series": series,
            }
        else:
            fixture(root / "throughput.bin", args.file_mib)
            digest = fixture(root / "large.bin", 128)
            result = run_server(args, root, lambda port: benchmark(port, args, digest))
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
