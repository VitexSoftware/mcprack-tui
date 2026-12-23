#!/usr/bin/env python3
"""Runs core-check against a fake mcprack on a free loopback port."""
import json
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit


class Fake(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, status, body, headers=()):
        raw = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        if status != 204:
            self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        if status != 204:
            self.wfile.write(raw)

    def llm(self, body):
        """The LLM gateway: the model name picks the behaviour."""
        model = json.loads(body).get("model", "")
        if model in ("denied", "missing"):
            status = 403 if model == "denied" else 404
            return self.reply(status, {"error": {"message": f"model {model}", "type": "x", "code": model}})
        self.close_connection = True
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Connection", "close")
        self.end_headers()

        def send(data):
            self.wfile.write(f"data: {data}\n\n".encode())
            self.wfile.flush()

        def delta(text):
            send(json.dumps({"choices": [{"delta": {"content": text}}]}))

        delta("Ahoj ")
        if model == "dropped":
            return
        for _ in range(3):
            time.sleep(0.4)  # longer in total than the client's timeout
            delta(model + " ")
        send(json.dumps({"choices": [{"delta": {}, "finish_reason": "stop"}]}))
        send("[DONE]")

    def handle_any(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        parts = urlsplit(self.path)
        if parts.path == "/health":
            had = "Authorization" in self.headers
            return self.reply(503, {"status": "degraded", "had_token": had})
        if self.headers.get("Authorization") != "Bearer mcr_test":
            return self.reply(401, {"error": {"code": "unauthorized", "message": "no token"}})
        if parts.path == "/llm/v1/chat/completions":
            return self.llm(body)
        path = parts.path.removeprefix("/api/v1")
        page = int(parse_qs(parts.query).get("page", ["1"])[0])
        if path == "/me":
            return self.reply(200, {"data": {"username": "alice"}})
        if path == "/paged":
            rows = list(range(5))[(page - 1) * 2:page * 2]
            return self.reply(200, {"data": rows, "pagination": {"page": page, "pages": 3, "total": 5}})
        if path == "/paged-broken":
            if page == 2:
                return self.reply(500, {})
            return self.reply(200, {"data": [1], "pagination": {"page": 1, "pages": 2}})
        if path.startswith("/status/"):
            error = {"code": "some_code", "message": "reason text\x1b[31m"}
            return self.reply(int(path.rsplit("/", 1)[1]), {"error": error}, [("Retry-After", "17")])
        if path == "/html-error":
            return self.reply(502, b"<html>Bad gateway</html>")
        if path == "/html":
            return self.reply(200, b"<html>hello</html>")
        if path == "/redirect":
            return self.reply(302, b"", [("Location", "/api/v1/me")])
        if path == "/no-content":
            return self.reply(204, b"")
        if path == "/slow":
            time.sleep(1.5)
        return self.reply(200, {"data": {"method": self.command, "path": parts.path, "body": body}})

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = handle_any

    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            pass  # the client gave up on /slow


server = ThreadingHTTPServer(("127.0.0.1", 0), Fake)
server.daemon_threads = True
threading.Thread(target=server.serve_forever, daemon=True).start()
sys.exit(subprocess.run([sys.argv[1], f"http://127.0.0.1:{server.server_port}"]).returncode)
