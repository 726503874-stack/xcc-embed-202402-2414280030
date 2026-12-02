"""Thread-safe, in-memory cache. Only a valid ENV refreshes sample age."""
from collections import deque
from datetime import datetime
import threading
import time
import uuid

ACTIVE_SYNC = {"queued", "probing", "sending", "waiting_confirmation"}


class SyncBusy(RuntimeError):
    pass


class SerialUnavailable(RuntimeError):
    pass


class GatewayState:
    def __init__(self, port=None, clock=time.monotonic, wall=None):
        self.lock = threading.RLock()
        self.clock = clock
        self.wall = wall or (lambda: datetime.now().astimezone())
        self.port = port
        self.connected = False
        self.generation = 0
        self.serial_error = "尚未连接串口"
        self.latest = None
        self.history = deque(maxlen=180)
        self.sensor = dict(state="waiting", error=None)
        self.valid_generation = None
        self.sync = dict(id=None, state="idle", message="尚未校时", requested_at=None,
                         confirmed_at=None, board_time=None)
        self.counters = dict(valid_samples=0, parse_errors=0, ack_count=0)

    def _iso(self):
        return self.wall().isoformat(timespec="milliseconds")

    def connect(self):
        with self.lock:
            self.connected = True
            self.generation += 1
            self.serial_error = None
            self.sensor = dict(state="waiting", error=None)
            self.valid_generation = None

    def disconnect(self, reason):
        with self.lock:
            self.connected = False
            self.serial_error = str(reason)
            self.sensor = dict(state="waiting", error=None)
            self.valid_generation = None
            if self.sync["state"] in ACTIVE_SYNC:
                self.sync.update(state="failed", message="串口断开，校时未确认")

    def parse_errors(self, count):
        with self.lock:
            self.counters["parse_errors"] += count

    def ingest(self, message):
        with self.lock:
            kind = message["kind"]
            if kind == "ENV":
                wall = self.wall()
                sample = dict(sequence=message["sequence"], temperature=message["temperature"],
                              humidity=message["humidity"], board_time=message["board_time"],
                              weekday=message["weekday"],
                              received_at=wall.isoformat(timespec="milliseconds"),
                              received_time=wall.strftime("%H:%M:%S"))
                self.latest = dict(sample, _mono=self.clock())
                self.history.append(sample)
                self.valid_generation = self.generation
                self.serial_error = None
                self.sensor = dict(state="ok", error=None)
                self.counters["valid_samples"] += 1
            elif kind == "ERR" and message["subsystem"] == "DHT11":
                self.sensor = dict(state="error", error=message["error"])
            elif kind == "ACK":
                self.counters["ack_count"] = message["count"]
            elif kind == "ERR" and message["subsystem"] == "UART":
                self.serial_error = "开发板串口错误：" + message["error"]
                self.valid_generation = None
            # A TIME line only completes an active transaction in SerialWorker.
            # Neither ACK nor TIME changes sensor state or sample timestamps.

    def queue_sync(self):
        with self.lock:
            if not self.connected:
                raise SerialUnavailable("串口未连接，无法排队校时")
            if self.sync["state"] in ACTIVE_SYNC:
                raise SyncBusy("已有校时请求正在处理")
            self.sync = dict(id=uuid.uuid4().hex, state="queued", message="已排队，等待开发板确认",
                             requested_at=self._iso(), confirmed_at=None, board_time=None)
            return dict(self.sync)

    def claim_sync(self):
        with self.lock:
            if self.sync["state"] != "queued" or not self.connected:
                return None
            self.sync.update(state="probing", message="正在恢复七字节组包边界")
            return self.sync["id"]

    def sync_stage(self, request_id, stage, message, **extra):
        with self.lock:
            if self.sync["id"] == request_id and self.sync["state"] in ACTIVE_SYNC:
                self.sync.update(state=stage, message=message, **extra)

    def confirm_sync(self, request_id, board_time):
        with self.lock:
            if self.sync["id"] == request_id and self.sync["state"] == "waiting_confirmation":
                self.sync.update(state="confirmed", message="开发板已确认校时成功",
                                 board_time=board_time, confirmed_at=self._iso())

    def snapshot(self):
        with self.lock:
            latest = None
            age = None
            if self.latest:
                latest = {k: v for k, v in self.latest.items() if not k.startswith("_")}
                age = max(0.0, self.clock() - self.latest["_mono"])
                latest["age_seconds"] = round(age, 1)
            stale = age is None or age > 7.0
            if not self.connected:
                status = "disconnected"
            elif self.sensor["state"] == "error":
                status = "stale" if stale else "sensor_error"
            elif self.valid_generation != self.generation:
                status = "waiting"
            elif stale:
                status = "stale"
            else:
                status = "normal"
            return dict(source="hardware", server_time=self._iso(),
                        serial=dict(port=self.port, connected=self.connected,
                                    generation=self.generation, error=self.serial_error),
                        status=status, latest=latest, sensor=dict(self.sensor), stale=stale,
                        history=[dict(item) for item in self.history], sync=dict(self.sync),
                        counters=dict(self.counters))

