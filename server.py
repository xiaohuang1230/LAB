"""Windows 本机联调入口。由单线程 HTTPServer 串行访问同一 DataService。"""
import ctypes
import json
import sys
import tempfile
import webbrowser
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import urlsplit, parse_qs

root = Path(__file__).resolve().parent
dll = ctypes.CDLL(str(root / "lab.dll"))
call = dll.lab_call
call.restype = ctypes.c_char_p
call.argtypes = [ctypes.c_char_p] * 7


def invoke(op, *args):
    if any(not isinstance(v, str) or "\0" in v for v in args):
        raise ValueError("无效输入")
    if len(args) > 6:
        raise ValueError("参数过多")
    return call(*(v.encode() for v in (op, *args, *([""] * (6 - len(args))))))


class Handler(BaseHTTPRequestHandler):
    def send(self, body, kind="application/json", name=None):
        self.send_response(200)
        self.send_header("Content-Type", kind + "; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        if name:
            self.send_header("Content-Disposition", f'attachment; filename="{name}.csv"')
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.headers.get("Host") != host:
            return self.send_error(403)
        url = urlsplit(self.path)
        if url.path == "/lab":
            return self.send((root / "index.html").read_bytes(), "text/html")
        assets = {"/admin.js": ("admin.js", "text/javascript"),
                  "/admin.css": ("admin.css", "text/css")}
        if url.path in assets:
            name, kind = assets[url.path]
            return self.send((root / name).read_bytes(), kind)
        if url.path in ("/csv/0", "/csv/1"):
            op = "devices" if url.path.endswith("0") else "records"
            project = parse_qs(url.query).get("p", [""])[0]
            with tempfile.TemporaryDirectory(dir=".") as tmp:
                path = Path(tmp) / "export.csv"
                result = invoke(op, str(Path(tmp).resolve().relative_to(Path.cwd()) / path.name), project)
                if "error" in json.loads(result):
                    return self.send(result)
                return self.send(path.read_bytes(), "text/csv", op)
        self.send_error(404)

    def do_POST(self):
        if (self.headers.get("Host") != host or self.headers.get("Origin") != "http://" + host
                or self.headers.get("X-Lab") != "1"):
            return self.send_error(403)
        fields = {"read": [], "save": [], "borrow": ["d","p","u","start","due"],
                  "return": ["id","back","cond","note"],
                  "project_add": ["id","name","leader","desc"],
                  "project_update": ["id","name","leader","desc"],
                  "person_add": ["id","name","p","role","phone"],
                  "person_update": ["id","name","p","role","phone"],
                  "device_add": ["id","name","model","p","purchase","place"],
                  "device_update": ["id","name","model","p","purchase","place"]}
        try:
            op = self.path.split("/")[-1]
            size = int(self.headers["Content-Length"])
            if not 0 < size <= 32768 or self.path != "/api/" + op:
                raise ValueError()
            data = json.loads(self.rfile.read(size))
            self.send(invoke(op, *(data[k] for k in fields[op])))
        except (KeyError, TypeError, ValueError):
            self.send_error(400)


if __name__ == "__main__":
    initial = json.loads(invoke("load", sys.argv[1] if len(sys.argv) > 1 else "data"))
    if "error" in initial:
        sys.exit(initial["error"])
    with HTTPServer(("127.0.0.1", 0), Handler) as server:
        host = "127.0.0.1:" + str(server.server_port)
        address = "http://" + host + "/lab"
        print(address, flush=True)
        if "--no-browser" not in sys.argv:
            webbrowser.open(address)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
