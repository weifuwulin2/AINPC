import json
import os
import subprocess
import sys
import threading
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

QA_SEND = "你好，今天村里有什么新闻？"
PLAYER_REPLY = "我在看守村庄。"
DEFAULT_ANSWER = "午饭吃过了吗？"


class _Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, format, *args):
        return

    def do_POST(self):
        if not self.path.split("?", 1)[0].rstrip("/").endswith("chat/completions"):
            self.send_response(404)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        try:
            length = int(self.headers.get("Content-Length", "0") or "0")
        except ValueError:
            length = 0
        raw = self.rfile.read(length) if length > 0 else b""
        try:
            payload = json.loads(raw.decode("utf-8")) if raw else {}
        except Exception:
            payload = {}
        prompt = ""
        messages = payload.get("messages") if isinstance(payload, dict) else None
        if isinstance(messages, list):
            for message in reversed(messages):
                if isinstance(message, dict) and isinstance(message.get("content"), str):
                    prompt = message["content"]
                    break
        content = PLAYER_REPLY if QA_SEND in prompt else DEFAULT_ANSWER
        speech = json.dumps(dict(Speech=content, Emotion="Happy", Intention="Talk"), ensure_ascii=False)
        body = {
            "id": "chatcmpl-local",
            "object": "chat.completion",
            "created": 0,
            "model": payload.get("model", "local-mock") if isinstance(payload, dict) else "local-mock",
            "choices": [{"index": 0, "message": {"role": "assistant", "content": speech}, "finish_reason": "stop"}],
            "usage": {"prompt_tokens": 0, "completion_tokens": 0, "total_tokens": 0},
        }
        data = json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def fixture():
    server = ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
    host, port = server.server_address[:2]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://{host}:{port}/chat/completions"
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)


project = Path(__file__).resolve().parent.parent
engine = Path(os.getenv("UE_ROOT", "D:/Unreal/UE_5.9")) / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
uproject = project / "AINPC.uproject"
output = project / "Saved/Logs/VillageChatLauncher.log"
launch_args = [
    "-EmberwatchQA",
    "-VillageChatQA", "-NullRHI", "-nosound", "-nosplash", "-unattended", "-NoP4", "-NoCrashDialog",
    "-ExecCmds=Automation RunTests AINPC.Village.Chat;Quit", "-TestExit=Automation Test Queue Empty",
    f"-abslog={output}",
]
with fixture() as url:
    env = dict(os.environ, DEEPSEEK_API_KEY="local-fixture", AINPC_LLM_URL=url, ENGINE=str(engine), PROJECT=str(uproject))
    r = subprocess.run(
        ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "RemoteSigned", "-File", str(Path(__file__).resolve().parent / "Play.ps1")] + launch_args,
        env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=140,
    )
s = output.read_text(encoding="utf8", errors="ignore") if output.exists() else ""
lines = s.splitlines()
player = [l for l in lines if "LogTemp: [Player] Said:" in l]
reply_pair = 0 <= s.find("ChatQA player reply received") < s.find("ChatQA NPC reply received")
answer_recorded = "DeliverConversation: answer recorded in" in s
before_input = s.partition("LogTemp: [Player] Said:")[0]
silent = "Stored: I saw Player" in before_input and "[Roleplay] Sending request" not in before_input
completed = any("Test Completed. Result={" in line and "Path={AINPC.Village.Chat}" in line for line in lines)
clean_exit = r.returncode == 0 and (
    "TEST COMPLETE. EXIT CODE: 0" in s or "LogAutomationCommandLine: Shutting down. ExitCode=0 GIsCriticalError=0" in s
)
ok = silent and "Auto-speak triggered" in s and completed and clean_exit and len(player) == 1 and reply_pair and answer_recorded
print(f"Chat test silent={silent} exit={r.returncode} submissions={len(player)} replies={reply_pair} memory={answer_recorded}")
sys.exit(0 if ok else 1)
