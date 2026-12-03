# Fake Tuya 3.5 plug on 127.0.0.1:6668 (local_key "0123456789abcdef"), built on tinytuya's codec.
# Run: .venv/bin/python -I tools/fake_tuya_plug.py
import hmac, json, os, socket, struct
from hashlib import sha256
from tinytuya.core.message_helper import TuyaMessage, pack_message, unpack_message
from tinytuya.core.XenonDevice import XenonDevice

KEY = b"0123456789abcdef"
state = {"1": False, "9": 0, "20": 162, "21": 0, "22": 15000, "23": 2307}


def recv_frame(c):
    head = c.recv(18, socket.MSG_WAITALL)
    if len(head) < 18:
        return None
    return head + c.recv(struct.unpack(">I", head[14:18])[0] + 4, socket.MSG_WAITALL)


def send(c, seq, cmd, payload, key, retcode=None):
    c.sendall(pack_message(TuyaMessage(seq, cmd, retcode, payload, 0, True, 0x6699, os.urandom(12)), hmac_key=key))


def serve(c):
    local_nonce = unpack_message(recv_frame(c), hmac_key=KEY, no_retcode=None).payload
    remote_nonce = os.urandom(16)
    send(c, 1, 4, remote_nonce + hmac.new(KEY, local_nonce, sha256).digest(), KEY, retcode=0)
    fin = unpack_message(recv_frame(c), hmac_key=KEY, no_retcode=None).payload
    assert fin == hmac.new(KEY, remote_nonce, sha256).digest()
    d = XenonDevice("x" * 20, "127.0.0.1", KEY.decode(), version=3.5)
    d.local_nonce, d.remote_nonce = local_nonce, remote_nonce
    d._negotiate_session_key_generate_finalize()
    session = d.local_key
    msg = unpack_message(recv_frame(c), hmac_key=session, no_retcode=None)
    if msg.cmd == 0x10:
        send(c, 2, 0x10, json.dumps({"dps": state}).encode(), session, retcode=0)
    elif msg.cmd == 0x0D:
        state.update(json.loads(msg.payload[msg.payload.index(b"{"):])["data"]["dps"])
        send(c, 2, 0x0D, b"", session, retcode=0)
        send(c, 3, 8, b"3.5" + b"\0" * 12 + json.dumps({"dps": state}).encode(), session)
    print("served", msg.cmd, state, flush=True)


srv = socket.create_server(("127.0.0.1", 6668))
while True:
    conn, _ = srv.accept()
    with conn:
        try:
            serve(conn)
        except Exception as e:
            print("error", repr(e), flush=True)
