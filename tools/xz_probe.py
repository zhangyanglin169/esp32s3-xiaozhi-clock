"""小智云端协议探针：模拟设备连一次，打印服务器所有回包与关闭原因。"""
import asyncio
import json
import ssl
import sys
import uuid

import websockets

URL = "wss://api.tenclass.net/xiaozhi/v1/"
DEVICE_ID = "d0:cf:13:16:cf:14"

HELLO = {
    "type": "hello",
    "version": 1,
    "transport": "websocket",
    "features": {"mcp": True},
    "audio_params": {
        "format": "opus",
        "sample_rate": 16000,
        "channels": 1,
        "frame_duration": 60,
    },
}


async def main():
    headers = {
        "Authorization": "Bearer test-token",
        "Protocol-Version": "1",
        "Device-Id": "d0cf1316cf14",
        "Client-Id": "d0cf1316cf14",
    }
    ctx = ssl.create_default_context()
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE

    try:
        async with websockets.connect(
            URL, additional_headers=headers, ssl=ctx, open_timeout=15
        ) as ws:
            print("[probe] ws opened", flush=True)
            await ws.send(json.dumps(HELLO, ensure_ascii=False))
            print("[probe] hello sent", flush=True)
            while True:
                try:
                    msg = await asyncio.wait_for(ws.recv(), timeout=12)
                except asyncio.TimeoutError:
                    print("[probe] 12s 无数据", flush=True)
                    break
                if isinstance(msg, str):
                    print("[probe] <- TEXT", msg[:800], flush=True)
                else:
                    print(f"[probe] <- BIN {len(msg)} bytes", flush=True)
    except Exception as e:
        print(f"[probe] EXC {type(e).__name__}: {e}", flush=True)
        rcvd = getattr(e, "rcvd", None)
        if rcvd is not None:
            print(f"[probe] close code={rcvd.code} reason={rcvd.reason!r}", flush=True)


asyncio.run(main())

