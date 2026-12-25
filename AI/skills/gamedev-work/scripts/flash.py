"""DeepSeek Flash transport. No redirects, user-supplied endpoints or credential logging."""
import ctypes
import http.client
import json
import os
from pathlib import Path
import re
import time

MODEL = "deepseek-flash"
SECRET = re.compile(r"sk-[A-Za-z0-9_-]{16,}|-----BEGIN [A-Z ]*PRIVATE KEY-----|"
                    r"(?i:bearer\s+[a-z0-9_.-]{18,}|(?:api[_-]?key|password|access[_-]?token|secret)"
                    r"""["']?\s*[:=]\s*["']?[a-zA-Z0-9_./+-]{16,})""")


class Refused(Exception):
    """Safe, constant diagnostic for the supervisor."""


def credential(launcher=False):
    for name in ("AINPC_DEV_DEEPSEEK_API_KEY", "DEEPSEEK_API_KEY"):
        if value := os.getenv(name):
            return value.strip(), name
    if launcher and os.name == "nt":
        # Same unique candidate convention as Emberwatch/Play.ps1. Read no file contents.
        folder = ctypes.create_unicode_buffer(260)
        if ctypes.windll.shell32.SHGetFolderPathW(None, 0x10, None, 0, folder) == 0:
            try:
                keys = [p.stem for p in Path(folder.value).glob("*.txt")
                        if p.is_file() and re.fullmatch(r"sk-[A-Za-z0-9_-]{20,}", p.stem)]
            except OSError:
                keys = []
            if len(keys) == 1:
                return keys[0], "launcher"
    raise Refused("no_unique_credential")


def call(key, messages, limit, event, gate=None):
    body = json.dumps(dict(model=MODEL, messages=messages, max_tokens=limit, temperature=0,
                           thinking={"type": "disabled"}, response_format={"type": "json_object"}),
                      ensure_ascii=False).encode()
    if len(body) > 150000 or SECRET.search(body.decode()) or key.encode() in body:
        raise Refused("unsafe_or_large_input")
    conn = http.client.HTTPSConnection("api.deepseek.com", timeout=90)
    try:
        conn.connect()
        if gate:
            gate.wait(timeout=25)
        conn.request("POST", "/chat/completions", body, {"Authorization": "Bearer " + key,
                                                      "Content-Type": "application/json"})
        event["sent_ns"] = time.monotonic_ns()
        resp = conn.getresponse()
        event["http"] = resp.status
        if resp.status != 200:
            raise Refused("http_" + str(resp.status))
        raw = resp.read(2_000_001)
        event["received_ns"] = time.monotonic_ns()
        if len(raw) > 2_000_000 or key.encode() in raw:
            raise Refused("unsafe_or_large_response")
        result = json.loads(raw)
        model, rid = result.get("model"), result.get("id")
        if model != MODEL or not isinstance(rid, str) or not re.fullmatch(r"[\w.-]{5,128}", rid):
            raise Refused("missing_id_or_unexpected_model")
        usage = result.get("usage") or {}
        event.update(model=model, request_id=rid, **{k: usage.get(k) for k in
                      ("prompt_tokens", "completion_tokens", "total_tokens") if type(usage.get(k)) is int})
        choice = result["choices"][0]
        if choice["finish_reason"] != "stop":
            raise Refused("incomplete_response")
        content = choice["message"]["content"]
        if SECRET.search(content) or key in content:
            raise Refused("unsafe_response")
        return json.loads(content)
    finally:
        conn.close()
        event["end_ns"] = time.monotonic_ns()
