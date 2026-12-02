"""One serial owner handles streaming samples, reconnects and time transactions."""
from datetime import datetime
import logging
import threading
import time

try:
    from .protocol import LineDecoder, make_packet
except ImportError:
    from protocol import LineDecoder, make_packet

LOG = logging.getLogger("env_gateway")


class SyncFailure(RuntimeError):
    pass


class SerialWorker(threading.Thread):
    def __init__(self, state, serial_factory=None, now=None, ack_timeout=1.0,
                 confirm_timeout=2.5, probe_guard=0.06, reconnect_delay=1.0):
        super().__init__(name="serial-owner", daemon=True)
        self.state = state
        self.serial_factory = serial_factory
        self.now = now or (lambda: datetime.now().astimezone())
        self.ack_timeout = ack_timeout
        self.confirm_timeout = confirm_timeout
        self.probe_guard = probe_guard
        self.reconnect_delay = reconnect_delay
        self.stopping = threading.Event()
        self.serial = None
        self.decoder = LineDecoder()
        self.last_ack = None

    def stop(self):
        self.stopping.set()

    def _open(self):
        if self.serial_factory:
            return self.serial_factory()
        import serial
        return serial.Serial(self.state.port, 115200, timeout=0.025, write_timeout=1)

    def _pump(self):
        data = self.serial.read(1024)
        before = self.decoder.errors
        messages = self.decoder.feed(data)
        if self.decoder.errors > before:
            self.state.parse_errors(self.decoder.errors - before)
            LOG.warning("Discarded %d malformed serial lines", self.decoder.errors - before)
        for message in messages:
            self.state.ingest(message)
            if message["kind"] == "ACK":
                self.last_ack = message["count"]
            if message["kind"] in {"ENV", "ERR", "TIME"}:
                LOG.info("RX %s", message)
        return messages

    def _write(self, data):
        count = self.serial.write(data)
        if count != len(data):
            raise OSError("串口写入不完整，组包边界需重新探测")

    def _probe(self):
        # Every 0xFF is an ordinary invalid data byte, NOT a reserved frame head.
        # A rejected seven-byte group empties the fixed-size firmware parser.
        # Waiting after each ACK prevents sending another filler before its ERR.
        for _ in range(7):
            before_ack = self.last_ack
            self._write(b"\xff")
            deadline = time.monotonic() + self.ack_timeout
            ack_at = None
            aligned = False
            while not self.stopping.is_set():
                messages = self._pump()
                for message in messages:
                    if message["kind"] == "ACK":
                        if ack_at is not None:
                            raise SyncFailure("探测期间收到额外ACK，串口存在未完成数据")
                        if before_ack is not None and message["count"] != (before_ack + 1) & 0xffffffff:
                            raise SyncFailure("ACK计数不连续，未发送实际校时数据")
                        ack_at = time.monotonic()
                    elif message["kind"] == "ERR" and message["subsystem"] == "TIME":
                        aligned = True
                    elif message["kind"] == "ERR" and message["subsystem"] == "UART":
                        raise SyncFailure("开发板报告串口错误，需检查后重试")
                    elif message["kind"] == "TIME":
                        raise SyncFailure("探测期间收到意外TIME，未发送实际校时数据")
                now = time.monotonic()
                if ack_at is not None and now - ack_at >= self.probe_guard:
                    if aligned:
                        return
                    break
                if now >= deadline:
                    raise SyncFailure("边界探测未收到文本ACK；检查新版固件和端口")
            if self.stopping.is_set():
                raise SyncFailure("服务已停止，校时未确认")
        raise SyncFailure("7字节探测未收到非法包拒绝消息，未发送实际校时数据")

    def _perform_sync(self, request_id):
        self._probe()
        current = self.now()
        packet = make_packet(current)
        target = current.strftime("%Y-%m-%d %H:%M:%S")
        weekday = current.isoweekday()
        before_ack = self.last_ack
        self.state.sync_stage(request_id, "sending", "边界已对齐，正在发送电脑当前时间",
                              board_time=None)
        self._write(packet)
        self.state.sync_stage(request_id, "waiting_confirmation", "已发送，等待开发板TIME确认")
        acked = 0
        confirmation = None
        deadline = time.monotonic() + self.confirm_timeout
        while not self.stopping.is_set() and time.monotonic() < deadline:
            for message in self._pump():
                if message["kind"] == "ACK":
                    expected = (before_ack + acked + 1) & 0xffffffff
                    if acked >= 7 or message["count"] != expected:
                        raise SyncFailure("校时ACK计数不连续，开发板结果未确认")
                    acked += 1
                elif message["kind"] == "TIME":
                    if message["board_time"] != target or message["weekday"] != weekday:
                        raise SyncFailure("开发板TIME与本次发送时间不符")
                    confirmation = message
                elif message["kind"] == "ERR" and message["subsystem"] in {"TIME", "UART"}:
                    raise SyncFailure("开发板拒绝校时：" + message["error"])
            if acked == 7 and confirmation:
                self.state.confirm_sync(request_id, confirmation["board_time"])
                LOG.info("Sync confirmed request=%s time=%s", request_id, target)
                return
        raise SyncFailure("未收到匹配的开发板TIME确认，不能判定校时成功")

    def run(self):
        while not self.stopping.is_set():
            try:
                self.serial = self._open()
                self.decoder = LineDecoder()
                self.last_ack = None
                self.state.connect()
                LOG.info("Serial connected: %s", self.state.port)
                while not self.stopping.is_set():
                    self._pump()
                    request_id = self.state.claim_sync()
                    if request_id:
                        try:
                            self._perform_sync(request_id)
                        except SyncFailure as exc:
                            self.state.sync_stage(request_id, "failed", str(exc))
                            LOG.warning("Sync failed: %s", exc)
            except Exception as exc:
                # pyserial's SerialException inherits OSError on supported releases.
                # Keep HTTP and cache alive while the one serial owner retries.
                self.state.disconnect(str(exc))
                LOG.warning("Serial disconnected: %s", exc)
            finally:
                if self.serial is not None:
                    try:
                        self.serial.close()
                    except Exception:
                        pass
                    self.serial = None
            self.stopping.wait(self.reconnect_delay)
        self.state.disconnect("服务已停止")

