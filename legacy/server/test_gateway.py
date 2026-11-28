import http.server
import importlib.util
import json
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).parent
spec = importlib.util.spec_from_file_location("gateway", ROOT/"policy_gateway.py")
gateway = importlib.util.module_from_spec(spec);spec.loader.exec_module(gateway)

class TestGateway(unittest.TestCase):
    def test_enforcement_and_forwarding(self):
        class Upstream(http.server.BaseHTTPRequestHandler):
            def log_message(self,*args): pass
            def do_POST(self):
                data=self.rfile.read(int(self.headers["Content-Length"]))
                self.server.received=json.loads(data)
                raw=b'{"access_token":"TEST_TOKEN_1234567890"}'
                self.send_response(200);self.send_header("Content-Length",str(len(raw)));self.end_headers();self.wfile.write(raw)
        upstream=http.server.ThreadingHTTPServer(("127.0.0.1",0),Upstream)
        upstream.received=None
        t=threading.Thread(target=upstream.serve_forever,daemon=True);t.start()
        with tempfile.TemporaryDirectory(prefix="hx-gateway-test-") as folder:
            policy=pathlib.Path(folder)/"policy.json"
            value={"latest_version_code":7,"min_supported_version_code":7,"disabled_versions":[],"version_name":"1.7.0","download_url":"","announcement_id":"n1","announcement":"测试公告"}
            policy.write_text(json.dumps(value),encoding="utf-8")
            with socket.socket() as s:s.bind(("127.0.0.1",0));port=s.getsockname()[1]
            proc=subprocess.Popen([sys.executable,str(ROOT/"policy_gateway.py"),"--port",str(port),"--policy",str(policy),"--upstream",f"http://127.0.0.1:{upstream.server_port}"])
            opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
            def call(path,version=None,body=None):
                headers={"Content-Type":"application/json"}
                if version is not None:headers["X-Client-Version-Code"]=str(version)
                req=urllib.request.Request(f"http://127.0.0.1:{port}"+path,data=body,headers=headers)
                try:result=opener.open(req,timeout=3)
                except urllib.error.HTTPError as e:result=e
                with result:return result.status,json.load(result)
            try:
                for _ in range(50):
                    try:code,p=call("/v1/client/app-config");break
                    except OSError:time.sleep(.05)
                else:self.fail("gateway startup")
                self.assertEqual(code,200);self.assertEqual(p["announcement"],"测试公告")
                raw=b'{"key":"TEST-KEY-123456","device_id":"test-device"}'
                self.assertEqual(call("/v1/client/activate",None,raw)[0],426)
                self.assertEqual(call("/v1/client/activate",6,raw)[0],426)
                self.assertIsNone(upstream.received)
                self.assertEqual(call("/v1/client/activate",7,raw)[0],200)
                self.assertEqual(upstream.received["key"],"TEST-KEY-123456")
                value["disabled_versions"]=[7];policy.write_text(json.dumps(value),encoding="utf-8")
                self.assertEqual(call("/v1/client/rules",7)[0],426)
                policy.write_text("broken",encoding="utf-8")
                self.assertEqual(call("/v1/client/rules",7)[0],503)
            finally:
                proc.terminate();proc.wait(timeout=5)
                upstream.shutdown();upstream.server_close();t.join(timeout=5)

if __name__=="__main__":unittest.main()
