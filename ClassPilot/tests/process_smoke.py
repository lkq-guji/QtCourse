"""Validate both Windows executables on loopback with a temporary SQLite file."""
import json
import os
import re
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path


def wait_for(test, seconds=5):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        value = test()
        if value:
            return value
        time.sleep(0.05)
    raise AssertionError(f"Timed out: {test.__name__}")


def run(build, evidence):
    evidence.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, QT_FORCE_STDERR_LOGGING="1")
    with tempfile.TemporaryDirectory() as folder:
        database = Path(folder) / "smoke.sqlite"
        with (evidence / "monitor.log").open("wb") as monitor_log:
            monitor = subprocess.Popen(
                [str(build / "ClassPilot.exe"), "--headless", "--port", "0", "--database",
                 str(database), "--duration-ms", "10000"], env=env, stderr=monitor_log)
            simulator = None
            try:
                listening = wait_for(lambda: re.search(r"Listening on 127.0.0.1:\s*(\d+)",
                                     (evidence / "monitor.log").read_text(encoding="utf-8", errors="replace")))
                port = int(listening[1])

                # Random ports isolate the database-lock check from TCP port conflicts.
                contender = subprocess.run(
                    [str(build / "ClassPilot.exe"), "--headless", "--port", "0",
                     "--database", str(database), "--duration-ms", "1000"],
                    env=env, capture_output=True, timeout=5)
                (evidence / "database-lock.log").write_bytes(contender.stderr)
                assert contender.returncode == 1, f"Second monitor returned {contender.returncode}"
                assert b"Listening on" not in contender.stderr

                with (evidence / "simulator.log").open("wb") as simulator_log:
                    simulator = subprocess.Popen(
                        [str(build / "DeviceSimulator.exe"), "--headless", "--port", str(port),
                         "--heartbeat-ms", "300", "--telemetry-ms", "350", "--duration-ms", "2200"],
                        env=env, stderr=simulator_log)

                    def scalar(sql):
                        with closing(sqlite3.connect(database, timeout=1)) as connection:
                            return connection.execute(sql).fetchone()[0]

                    wait_for(lambda: scalar(
                        "SELECT count(DISTINCT device_id) FROM communication_logs WHERE msg_type='register' AND result='ok'") == 15)
                    wait_for(lambda: scalar("SELECT count(DISTINCT device_id) FROM telemetry_records") == 3)
                    assert simulator.wait(timeout=6) == 0
                    wait_for(lambda: scalar(
                        "SELECT count(DISTINCT device_id) FROM communication_logs WHERE msg_type='disconnect'") == 15)

                with socket.create_connection(("127.0.0.1", port), timeout=3) as peer:
                    def line(kind, seq, payload):
                        message = dict(schema_version="1.0", device_id="A101-ENV-01", classroom_id="A101",
                                       msg_type=kind, timestamp=datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
                                       seq=seq, payload=payload)
                        return (json.dumps(message, ensure_ascii=False) + "\n").encode()
                    registration = line("register", 1, dict(device_type="environment_sensor",
                                                           device_name="测试传感器", capabilities=[]))
                    peer.sendall(registration[:31])
                    peer.sendall(registration[31:] + b"{invalid}\n" + line("heartbeat", 2, {}))
                    with peer.makefile("rb") as incoming:
                        ack = json.loads(incoming.readline())
                        assert ack["msg_type"] == "register_ack" and ack["payload"]["success"]
                    wait_for(lambda: scalar("SELECT count(*) FROM communication_logs WHERE msg_type='invalid' AND result='rejected'"))
                    wait_for(lambda: scalar("SELECT count(*) FROM communication_logs WHERE msg_type='register' AND device_id='A101-ENV-01' AND result='ok'") == 2)
                    wait_for(lambda: scalar("SELECT count(*) FROM communication_logs WHERE msg_type='heartbeat' AND device_id='A101-ENV-01' AND result='ok'") >= 2)
                with closing(sqlite3.connect(database)) as connection:
                    rows = connection.execute(
                        "SELECT direction,msg_type,device_id,result,raw_message FROM communication_logs "
                        "WHERE device_id='A101-ENV-01' OR msg_type='invalid' ORDER BY id").fetchall()
                    (evidence / "traffic.jsonl").write_text("".join(
                        json.dumps(dict(zip(("direction","type","device","result","wire"), row)), ensure_ascii=False) + "\n"
                        for row in rows), encoding="utf-8")
                print("PASS: database lock, both EXEs, 15 registrations, 3 sensors saved, "
                      "disconnect, fragmented register, invalid JSON, reconnect")
                assert monitor.wait(timeout=12) == 0
            finally:
                for child in (simulator, monitor):
                    if child is not None and child.poll() is None:
                        child.terminate()
                        child.wait(timeout=5)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
