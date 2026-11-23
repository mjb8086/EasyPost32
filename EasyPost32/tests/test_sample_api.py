"""Real loopback HTTP checks for the manual JSON/XML sample API (no new packages)."""
from contextlib import closing
import http.client
import json
import multiprocessing
import socket
import time
import unittest
import xml.etree.ElementTree as ET

from LocalHttpServer.fixture import app, json_sample, run_server


class LoopbackCase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        context = multiprocessing.get_context("spawn")
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
            if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):
                listener.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
            listener.bind(("127.0.0.1", 0))
            listener.listen(128)
            cls.port = listener.getsockname()[1]
            ready = context.Event()
            process = context.Process(target=run_server, args=(listener, ready))
            process.start()

            def stop():
                if process.is_alive():
                    process.terminate()
                process.join(timeout=3)
                if process.is_alive():
                    process.kill()
                    process.join(timeout=3)
                process.close()
            cls.addClassCleanup(stop)
            deadline = time.monotonic() + 15
            while not ready.wait(0.05):
                if not process.is_alive():
                    raise RuntimeError("Sample API exited before becoming ready")
                if time.monotonic() >= deadline:
                    raise TimeoutError("Sample API readiness timed out")

    def send(self, method, path, body=None, headers=None):
        if isinstance(body, str):
            body = body.encode("utf-8")
        with closing(http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)) as connection:
            connection.request(method, path, body=body, headers=headers or {})
            response = connection.getresponse()
            return response.status, dict(response.getheaders()), response.read()

    def get_json(self, path):
        status, headers, body = self.send("GET", path)
        self.assertEqual(status, 200)
        self.assertTrue(headers["content-type"].startswith("application/json"))
        return json.loads(body)


class SampleApiTests(LoopbackCase):
    def test_nested_samples_include_all_json_types(self):
        sample = self.get_json("/samples/json/types")
        self.assertEqual(sample, json_sample())
        root = sample["collection"]
        self.assertIs(root["active"], True)
        self.assertIs(root["archived"], False)
        self.assertIsNone(root["optional"])
        self.assertEqual(root["empty"], {"string": "", "object": {}, "array": []})
        self.assertIn("\u65e5\u672c", root["name"])
        self.assertEqual(root["items"][1]["details"]["children"][0]["settings"]["limits"], [0, 10, None])
        self.assertEqual({type(value) for value in root["mixed"]}, {str, int, float, bool, type(None), dict})

    def test_all_six_top_level_json_types(self):
        for kind, expected in {"object": dict, "array": list, "string": str,
                               "number": float, "boolean": bool, "null": type(None)}.items():
            with self.subTest(kind=kind):
                self.assertIs(type(self.get_json(f"/samples/json/roots/{kind}")), expected)
        self.assertEqual(self.send("GET", "/samples/json/roots/unknown")[0], 404)

    def test_json_body_verbs_are_stateless_and_accept_nested_values(self):
        original = self.get_json("/samples/json/types")
        for method in ("POST", "PUT", "PATCH", "DELETE"):
            with self.subTest(method=method):
                status, headers, body = self.send(method, "/samples/json/methods?tag=one&tag=two",
                    json.dumps(original, ensure_ascii=False), {"Content-Type": "application/json; charset=utf-8"})
                self.assertEqual(status, 201 if method == "POST" else 200)
                result = json.loads(body)
                self.assertEqual(result["received"], original)
                self.assertEqual(result["method"], method)
                self.assertEqual(result["query"], [["tag", "one"], ["tag", "two"]])
                self.assertIs(result["persistent"], False)
                if method == "POST":
                    self.assertEqual(headers["location"], "/samples/json/methods")
        self.assertEqual(self.get_json("/samples/json/types"), original)

    def test_body_roots_accept_scalars_arrays_and_null(self):
        for value in (None, True, False, 42, -2.5, "Unicode \u65e5\u672c", [], {}, [None, {"a": True}]):
            with self.subTest(value=value):
                status, _, body = self.send("POST", "/samples/json/methods", json.dumps(value),
                                            {"Content-Type": "Application/Vnd.Sample+JSON; charset=UTF-8"})
                self.assertEqual(status, 201)
                self.assertEqual(json.loads(body)["received"], value)

    def test_get_head_and_options_semantics(self):
        status, headers, body = self.send("GET", "/samples/json/methods")
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(body)["method"], "GET")
        status, head_headers, body = self.send("HEAD", "/samples/json/methods")
        self.assertEqual(status, 200)
        self.assertEqual(body, b"")
        self.assertEqual(head_headers["content-type"], headers["content-type"])
        self.assertEqual(head_headers["content-length"], headers["content-length"])
        status, headers, body = self.send("OPTIONS", "/samples/json/methods")
        self.assertEqual(status, 200)
        methods = {"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"}
        self.assertEqual(set(json.loads(body)["methods"]), methods)
        self.assertEqual(set(headers["allow"].split(", ")), methods)

    def test_delete_body_is_optional_and_204_has_no_body(self):
        status, _, body = self.send("DELETE", "/samples/json/methods")
        self.assertEqual(status, 200)
        self.assertIsNone(json.loads(body)["received"])
        status, headers, body = self.send("DELETE", "/samples/json/no-content")
        self.assertEqual(status, 204)
        self.assertEqual(body, b"")
        self.assertNotIn("content-type", headers)

    def test_status_samples_are_json_and_preserve_error_status(self):
        for code in (200, 201, 202, 400, 401, 403, 404, 409, 422, 429, 500, 503):
            with self.subTest(code=code):
                status, headers, body = self.send("GET", f"/samples/json/status/{code}")
                self.assertEqual(status, code)
                self.assertEqual(json.loads(body)["status"], code)
                self.assertEqual(headers["content-type"],
                                 "application/problem+json" if code >= 400 else "application/json")
                if code in {429, 503}:
                    self.assertEqual(headers["retry-after"], "1")
                if code == 401:
                    self.assertIn("Bearer", headers["www-authenticate"])
        self.assertEqual(self.send("GET", "/samples/json/status/204")[0], 400)

    def test_invalid_json_input_has_safe_diagnostics(self):
        for raw in (b'{"private":}', b"\xff", b"NaN", b"Infinity", b"1e999", b""):
            with self.subTest(raw=raw):
                status, _, body = self.send("POST", "/samples/json/methods", raw,
                                            {"Content-Type": "application/json"})
                self.assertEqual(status, 400)
                self.assertNotIn(b"private", body)
        self.assertEqual(self.send("POST", "/samples/json/methods", "{}",
                                   {"Content-Type": "text/plain"})[0], 415)
        self.assertEqual(self.send("POST", "/samples/json/methods", b" " * (1024 * 1024 + 1),
                                   {"Content-Type": "application/json"})[0], 413)

    def test_large_samples_and_delay_have_bounded_parameters(self):
        result = self.get_json("/samples/json/large/25")
        self.assertEqual(len(result["items"]), result["count"])
        self.assertEqual(result["items"][24]["data"], json_sample())
        self.assertEqual(self.get_json("/samples/json/large/0")["items"], [])
        for path in ("/samples/json/large/1001", "/samples/json/large/-1",
                     "/samples/json/delay/3001", "/samples/json/delay/-1"):
            with self.subTest(path=path):
                self.assertEqual(self.send("GET", path)[0], 400)
        start = time.monotonic()
        self.assertEqual(self.get_json("/samples/json/delay/50")["delay_ms"], 50)
        self.assertGreaterEqual(time.monotonic() - start, 0.04)

    def test_raw_tokens_and_deliberately_malformed_json(self):
        status, _, body = self.send("GET", "/samples/json/tokens")
        self.assertEqual(status, 200)
        json.loads(body)
        for token in (b'"a":-0.00,"a":2', b"1e+9", b"123456789012345678901234567890", b"\\u0061\\/b"):
            self.assertIn(token, body)
        status, headers, body = self.send("GET", "/samples/json/malformed")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/json")
        with self.assertRaises(json.JSONDecodeError):
            json.loads(body)

    def test_xml_catalog_namespaces_head_and_statuses(self):
        status, headers, body = self.send("GET", "/samples/xml/catalog")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/xml")
        root = ET.fromstring(body)
        self.assertEqual(root.tag, "{urn:easypost32:sample}catalog")
        self.assertIn(b"<![CDATA[", body)
        self.assertIn("\u65e5\u672c", body.decode("utf-8"))
        status, head_headers, head_body = self.send("HEAD", "/samples/xml/catalog")
        self.assertEqual(status, 200)
        self.assertEqual(head_body, b"")
        self.assertEqual(int(head_headers["content-length"]), len(body))
        status, headers, body = self.send("GET", "/samples/xml/namespaces")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/soap+xml")
        self.assertEqual(ET.fromstring(body).tag, "{http://www.w3.org/2003/05/soap-envelope}Envelope")
        for code in (400, 404, 500):
            status, headers, body = self.send("GET", f"/samples/xml/status/{code}")
            self.assertEqual(status, code)
            self.assertTrue(headers["content-type"].startswith("text/xml"))
            self.assertEqual(ET.fromstring(body).attrib["status"], str(code))

    def test_xml_echo_is_exact_and_never_parses_external_entities(self):
        raw = b'<!DOCTYPE root [<!ENTITY ext SYSTEM "file:///never-open-this">]><root>&ext;</root>\r\n  '
        for method in ("POST", "PUT", "PATCH"):
            status, headers, body = self.send(method, "/xml-echo", raw, {"Content-Type": "application/xml"})
            self.assertEqual(status, 200)
            self.assertEqual(headers["content-type"], "application/soap+xml")
            self.assertEqual(body, raw)

    def test_xml_fixture_has_only_five_paths_and_one_malformed_sample(self):
        paths = {route.path for route in app.routes if route.path.startswith("/samples/xml/") or route.path == "/xml-echo"}
        self.assertEqual(len(paths), 5)
        status, headers, body = self.send("GET", "/samples/xml/malformed")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/xml")
        with self.assertRaises(ET.ParseError):
            ET.fromstring(body)


if __name__ == "__main__":
    unittest.main()
