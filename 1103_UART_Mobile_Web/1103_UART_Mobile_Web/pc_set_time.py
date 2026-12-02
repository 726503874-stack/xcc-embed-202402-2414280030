"""Send actual PC local time using the NEW text-message protocol, without HTTP."""
import argparse
from pathlib import Path
import sys
import time

ROOT = Path(__file__).resolve().parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
from gateway.state import GatewayState
from gateway.serial_worker import SerialWorker

def main(argv=None):
    parser = argparse.ArgumentParser(description="ENV Station 校时，等待开发板TIME确认才成功")
    parser.add_argument("--port", help="实际开发板串口")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args(argv)
    if args.dry_run:
        from datetime import datetime
        from gateway.protocol import make_packet
        now = datetime.now().astimezone()
        print("电脑当前本地时间:", now.isoformat(timespec="seconds"))
        print("HEX:", make_packet(now).hex(" ").upper())
        print("实际发送前会先探测组包边界。")
        return 0
    try:
        from serial.tools import list_ports
    except ImportError:
        parser.error("请执行 py -m pip install pyserial")
    if args.list:
        for port in list_ports.comports():
            print(port.device, port.description)
        return 0
    if not args.port:
        parser.error("请指定 --port COM实际端口号")
    state = GatewayState(port=args.port)
    worker = SerialWorker(state)
    worker.start()
    try:
        deadline = time.monotonic() + 4
        while time.monotonic() < deadline and not state.snapshot()["serial"]["connected"]:
            time.sleep(0.05)
        request = state.queue_sync()
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            sync = state.snapshot()["sync"]
            if sync["id"] == request["id"] and sync["state"] in {"confirmed", "failed"}:
                print(sync["message"], sync["board_time"] or "")
                return 0 if sync["state"] == "confirmed" else 1
            time.sleep(0.05)
        print("等待确认超时，校时未确认。", file=sys.stderr)
        return 1
    except (RuntimeError, ValueError) as exc:
        print("校时未完成:", exc, file=sys.stderr)
        return 1
    finally:
        worker.stop()
        worker.join(timeout=3)

if __name__ == "__main__":
    raise SystemExit(main())

