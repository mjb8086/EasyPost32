"""Send every checked-in sample request to a private real HTTP fixture."""
import json
from pathlib import Path
import re
import unittest
from urllib.parse import urlsplit
import xml.etree.ElementTree as ET

from test_sample_api import LoopbackCase


class SampleCollectionTests(LoopbackCase):
    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        path = Path(__file__).parent / "Fixtures/sample-api.dp32.json"
        cls.collection = json.loads(path.read_text(encoding="utf-8"))

    def requests(self, items=None):
        for item in self.collection["items"] if items is None else items:
            if item["type"] == "folder":
                yield from self.requests(item["items"])
            else:
                yield item

    def test_collection_has_safe_independent_requests_and_complete_method_coverage(self):
        requests = list(self.requests())
        self.assertEqual(self.collection["format"], "EasyPost32.collection")
        self.assertEqual(self.collection["version"], 1)
        self.assertEqual(len(requests), 39)
        self.assertEqual(len({item["id"] for item in requests}), len(requests))
        self.assertEqual({item["request"]["method"] for item in requests},
                         {"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"})
        self.assertEqual(len(self.collection["items"][1]["items"]), 5)
        for variable in self.collection["variables"]:
            self.assertIs(variable["secret"], False)
        for item in requests:
            self.assertIs(item["request"]["verifyTls"], True)
            if item["request"]["method"] in {"GET", "HEAD", "OPTIONS"}:
                self.assertEqual(item["request"]["body"], "")

    def test_every_collection_request_reaches_its_documented_response(self):
        variables = {value["name"]: value["value"] for value in self.collection["variables"]}
        self.assertEqual(variables["baseUrl"], "http://127.0.0.1:8080")
        variables["baseUrl"] = f"http://127.0.0.1:{self.port}"

        def resolve(text):
            return re.sub(r"\{\{([^{}]+)\}\}", lambda match: variables[match[1]], text)

        # Send in reverse tree order to catch accidental create/update ordering requirements.
        for item in reversed(list(self.requests())):
            with self.subTest(request=item["name"]):
                request = item["request"]
                address = urlsplit(resolve(request["url"]))
                self.assertEqual(address.scheme, "http")
                self.assertEqual(address.hostname, "127.0.0.1")
                self.assertEqual(address.port, self.port)
                path = address.path + ("?" + address.query if address.query else "")
                headers = dict(line.split(": ", 1) for line in resolve(request["headersText"]).splitlines())
                source = resolve(request["body"]).encode("utf-8")
                status, response_headers, body = self.send(request["method"], path, source, headers)
                expected = {"sample-method-post": 201, "sample-invalid-input": 400,
                            "sample-wrong-type": 415, "sample-no-content": 204, "sample-xml-error": 404}
                code = int(path.rsplit("/", 1)[1]) if item["id"].startswith("sample-status-") else expected.get(item["id"], 200)
                self.assertEqual(status, code)
                if request["method"] == "HEAD" or status == 204:
                    self.assertEqual(body, b"")
                    continue
                media_type = response_headers["content-type"].split(";", 1)[0]
                is_xml = item["id"].startswith("sample-xml-")
                self.assertIn(media_type, {"application/xml", "application/soap+xml", "text/xml"} if is_xml else
                              {"application/json", "application/problem+json"})
                if item["id"] in {"sample-malformed-response", "sample-xml-malformed"}:
                    with self.assertRaises(ET.ParseError if is_xml else json.JSONDecodeError):
                        ET.fromstring(body) if is_xml else json.loads(body)
                else:
                    ET.fromstring(body) if is_xml else json.loads(body)
                if item["id"] in {"sample-raw-echo", "sample-xml-echo"}:
                    self.assertEqual(body, source)
                if request["method"] in {"POST", "PUT", "PATCH", "DELETE"} and path.startswith("/samples/json/methods") and status < 400:
                    self.assertEqual(json.loads(body)["received"], json.loads(source))


if __name__ == "__main__":
    unittest.main()
