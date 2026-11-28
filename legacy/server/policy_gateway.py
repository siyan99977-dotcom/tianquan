#!/usr/bin/env python3
"""Loopback-only policy gateway; preserve the existing license service upstream."""
import argparse
import http.server
import json
import pathlib
import urllib.error
import urllib.parse
import urllib.request

def load_policy(path):
    p = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    for name in ("latest_version_code", "min_supported_version_code"):
        if type(p.get(name)) is not int or not 1 <= p[name] <= 100000000:
            raise ValueError(name)
    if p["min_supported_version_code"] > p["latest_version_code"]:
        raise ValueError("minimum exceeds latest")
    disabled = p.get("disabled_versions", [])
    if not isinstance(disabled, list) or len(disabled) > 128 or any(type(x) is not int or not 0 <= x <= 100000000 for x in disabled):
        raise ValueError("disabled_versions")
    for k, limit in (("version_name",64),("download_url",2048),("announcement_id",128),("announcement",8192)):
        if not isinstance(p.get(k,""),str) or len(p.get(k,"").encode()) > limit:
            raise ValueError(k)
    url = urllib.parse.urlsplit(p.get("download_url", ""))
    if p.get("download_url") and (url.scheme != "https" or not url.hostname or url.username or url.password):
        raise ValueError("download_url must be HTTPS")
    if p.get("announcement") and not p.get("announcement_id"):
        raise ValueError("announcement needs an id")
    return p

def allowed(p, version):
    return version >= p["min_supported_version_code"] and version not in p.get("disabled_versions", [])

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8787)
    ap.add_argument("--policy", default=str(pathlib.Path(__file__).with_name("policy.json")))
    ap.add_argument("--upstream", required=True, help="Existing license API base on loopback, e.g. http://127.0.0.1:8000")
    args = ap.parse_args()
    upstream = urllib.parse.urlsplit(args.upstream)
    if upstream.scheme not in ("http", "https") or upstream.hostname not in ("127.0.0.1", "localhost", "::1") or upstream.username or upstream.password or upstream.query or upstream.fragment:
        ap.error("upstream must be a loopback HTTP(S) base URL")
    load_policy(args.policy)
    class NoRedirect(urllib.request.HTTPRedirectHandler):
        def redirect_request(self, *args, **kwargs):
            return None
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass  # Never log license bodies, tokens, or query strings.

        def send_json(self, code, value):
            data = json.dumps(value, ensure_ascii=False).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def handle_api(self):
            path = urllib.parse.urlsplit(self.path).path
            try:
                policy = load_policy(args.policy)
            except (ValueError, OSError, TypeError):
                return self.send_json(503, {"error":"version policy unavailable"})
            if self.command == "GET" and path == "/v1/client/app-config":
                return self.send_json(200, policy)
            if (self.command, path) not in (("POST","/v1/client/activate"),("GET","/v1/client/rules")):
                return self.send_json(404, {"error":"not found"})
            try:
                raw = self.headers.get("X-Client-Version-Code", "")
                if not raw.isascii() or not raw.isdecimal() or len(raw)>9:
                    raise ValueError("missing client version")
                version = int(raw)
            except ValueError:
                return self.send_json(426, {"error":"client upgrade required"})
            if not allowed(policy, version):
                return self.send_json(426, {"error":"this client version is disabled"})
            body = None
            if self.command == "POST":
                try:
                    length = int(self.headers.get("Content-Length", "-1"))
                    if not 0 <= length <= 65536:
                        raise ValueError()
                except ValueError:
                    return self.send_json(400, {"error":"invalid body size"})
                body = self.rfile.read(length)
                if len(body) != length:
                    return self.send_json(400, {"error":"incomplete body"})
            headers = {k:self.headers[k] for k in ("Authorization","Content-Type","Accept","X-Client-Version-Code","X-Client-Version") if k in self.headers}
            req = urllib.request.Request(args.upstream.rstrip("/")+path, data=body, headers=headers, method=self.command)
            try:
                try:
                    response = opener.open(req, timeout=15)
                except urllib.error.HTTPError as e:
                    response = e
                with response:
                    data = response.read(4*1024*1024+1)
                    if len(data)>4*1024*1024:
                        return self.send_json(502, {"error":"upstream response too large"})
                    self.send_response(response.status)
                    self.send_header("Content-Type", response.headers.get("Content-Type","application/json"))
                    self.send_header("Cache-Control","no-store")
                    self.send_header("Content-Length",str(len(data)))
                    self.end_headers(); self.wfile.write(data)
            except (OSError, urllib.error.URLError):
                self.send_json(502, {"error":"license upstream unavailable"})

        do_GET = handle_api
        do_POST = handle_api

    server = http.server.ThreadingHTTPServer(("127.0.0.1",args.port), Handler)
    server.timeout = 15
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()

if __name__ == "__main__":
    main()
