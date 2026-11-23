"""Deterministic loopback fixture. All endpoints use synthetic data only."""
import asyncio
import json
import logging
from pathlib import Path

from fastapi import FastAPI, Request
from fastapi.responses import JSONResponse, PlainTextResponse, RedirectResponse, Response, StreamingResponse


app = FastAPI(docs_url=None, redoc_url=None, openapi_url=None)
METHODS = ["GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"]


@app.get("/ready")
async def ready():
    return PlainTextResponse("ready")


@app.get("/import-ref")
async def import_ref():
    app.state.import_ref_count = getattr(app.state, "import_ref_count", 0) + 1
    return JSONResponse({"name": "external", "in": "query", "example": "never fetched"})


@app.get("/import-ref-count")
async def import_ref_count():
    return PlainTextResponse(str(getattr(app.state, "import_ref_count", 0)))


@app.get("/fixture-ca.crl")
async def certificate_revocations():
    return Response(app.state.crl_bytes, media_type="application/pkix-crl")


@app.api_route("/inspect", methods=METHODS)
async def inspect(request: Request):
    response = JSONResponse({
        "method": request.method,
        "path": request.scope["raw_path"].decode("ascii"),
        "query": request.scope["query_string"].decode("ascii"),
        "headers": [[name.decode("latin1"), value.decode("latin1")]
                    for name, value in request.scope["headers"]],
        "body_hex": (await request.body()).hex(),
    })
    response.raw_headers.extend([(b"x-reply", b"one"), (b"x-reply", b"two")])
    return response


@app.api_route("/slow-inspect", methods=METHODS)
async def slow_inspect(request: Request):
    app.state.send_count = getattr(app.state, "send_count", 0) + 1
    await asyncio.sleep(2)
    return await inspect(request)


@app.get("/send-count")
async def send_count():
    return PlainTextResponse(str(getattr(app.state, "send_count", 0)))


@app.api_route("/echo", methods=METHODS)
async def echo(request: Request):
    return Response(await request.body(), media_type="application/octet-stream")


@app.api_route("/json-echo", methods=METHODS)
async def json_echo(request: Request):
    # Do not parse/reserialize: exercise both valid and malformed JSON responses.
    return Response(await request.body(), media_type="application/problem+json")


@app.api_route("/xml-echo", methods=METHODS)
async def xml_echo(request: Request):
    return Response(await request.body(), media_type="application/soap+xml")


@app.get("/status/{code}")
async def status(code: int):
    return PlainTextResponse(f"fixture status {code}", status_code=code)


@app.get("/delay/{milliseconds}")
async def delay(milliseconds: int):
    await asyncio.sleep(min(max(milliseconds, 0), 3000) / 1000)
    return PlainTextResponse("completed")


@app.api_route("/redirect/{remaining}", methods=METHODS)
async def redirect(remaining: int):
    return RedirectResponse(f"/redirect/{remaining - 1}" if remaining > 1 else "/inspect", status_code=307)


@app.api_route("/redirect303", methods=METHODS)
async def redirect303():
    return RedirectResponse("/inspect", status_code=303)


@app.get("/redirect-loop")
async def redirect_loop():
    return RedirectResponse("/redirect-loop", status_code=302)


@app.get("/redirect-cross")
async def redirect_cross(port: int):
    return RedirectResponse(f"http://127.0.0.1:{port}/inspect", status_code=302)


@app.get("/redirect-file")
async def redirect_file():
    return RedirectResponse("file:///not-a-real-file", status_code=302)


@app.get("/large/{size}")
async def large(size: int, request: Request):
    async def chunks():
        remaining = min(max(size, 0), 2 * 1024 * 1024)
        while remaining:
            if await request.is_disconnected():
                return
            count = min(remaining, 1024)
            yield b"x" * count
            remaining -= count
            await asyncio.sleep(0)
    return StreamingResponse(chunks(), media_type="text/plain")


@app.get("/headers/{size}")
async def headers(size: int):
    return PlainTextResponse("headers", headers={"X-Large": "x" * min(size, 16384)})


@app.get("/binary")
async def binary():
    return Response(b"\x00\x01\xffhello", media_type="application/octet-stream")


@app.get("/invalid-utf8")
async def invalid_utf8():
    return Response(b"\xc0\xaf", media_type="text/plain")


# Manual editor samples share this file and the existing server/test environment.
# They are stateless previews: POST/PUT/PATCH/DELETE never change later samples.
SAMPLE_HEADERS = {"Cache-Control": "no-store", "X-Sample-Mode": "stateless"}
SAMPLE_STATUSES = {200, 201, 202, 400, 401, 403, 404, 409, 422, 429, 500, 503}


def json_sample():
    """Every JSON type, mixed arrays, empty containers and several nesting levels."""
    return {
        "collection": {
            "name": "Synthetic caf\u00e9 / \u65e5\u672c / \U0001f680",
            "description": "A quoted \"string\", a backslash \\, a tab\tand a newline\n.",
            "active": True,
            "archived": False,
            "optional": None,
            "numbers": {"zero": 0, "integer": 42, "negative": -17,
                        "decimal": 3.14159, "small": 1.25e-8, "large": 6.022e23},
            "empty": {"string": "", "object": {}, "array": []},
            "items": [
                {"id": "alpha", "details": {"tags": ["one", "two"],
                    "measurements": [{"value": 12.5, "valid": True},
                                     {"value": None, "valid": False}]}},
                {"id": "beta", "details": {"matrix": [[1, 2], [3, 4]],
                    "children": [{"settings": {"enabled": True, "limits": [0, 10, None]}}]}},
            ],
            "mixed": ["text", 7, -2.5, True, False, None, {"nested": [[], {}, ["end"]]}],
        }
    }


def sample_problem(status_code, title):
    # Never include the submitted body or decoder exception text in diagnostics.
    return JSONResponse({"type": "about:blank", "title": title, "status": status_code,
                         "details": {"synthetic": True, "retryable": status_code in {429, 503}}},
                        status_code=status_code, media_type="application/problem+json",
                        headers=SAMPLE_HEADERS)


@app.api_route("/samples/json/methods", methods=METHODS)
async def sample_methods(request: Request):
    if request.method == "OPTIONS":
        return JSONResponse({"methods": METHODS, "body_methods": ["POST", "PUT", "PATCH", "DELETE"],
                             "persistent": False, "sample": json_sample()},
                            headers={**SAMPLE_HEADERS, "Allow": ", ".join(METHODS)})
    received = None
    if request.method in {"POST", "PUT", "PATCH", "DELETE"}:
        raw = bytearray()
        async for chunk in request.stream():
            raw.extend(chunk)
            if len(raw) > 1024 * 1024:
                return sample_problem(413, "Sample JSON input is limited to 1 MiB")
        if raw or request.method != "DELETE":
            media_type = request.headers.get("content-type", "").split(";", 1)[0].strip().lower()
            if not (media_type == "application/json" or
                    (media_type.startswith("application/") and media_type.endswith("+json"))):
                return sample_problem(415, "Use a JSON Content-Type")
            try:
                # JSON has no NaN/Infinity literals; reject them instead of serialising them back.
                def reject_constant(_):
                    raise ValueError("Non-JSON numeric constant")
                received = json.loads(raw.decode("utf-8"), parse_constant=reject_constant)
                # A token such as 1e999 overflows Python's float; it cannot be re-encoded as JSON.
                json.dumps(received, allow_nan=False)
            except (ValueError, UnicodeError, RecursionError):
                return sample_problem(400, "Invalid or unsupported UTF-8 JSON body")
    code = 201 if request.method == "POST" else 200
    headers = dict(SAMPLE_HEADERS)
    if code == 201:
        headers["Location"] = "/samples/json/methods"
    # HEAD describes the GET representation, including its exact Content-Length.
    return JSONResponse({"method": "GET" if request.method == "HEAD" else request.method, "persistent": False,
                         "query": list(request.query_params.multi_items()),
                         "received": received, "sample": json_sample()}, status_code=code, headers=headers)


@app.get("/samples/json/types")
async def sample_types():
    return JSONResponse(json_sample(), headers=SAMPLE_HEADERS)


@app.get("/samples/json/roots/{kind}")
async def sample_roots(kind: str):
    values = {"object": json_sample(), "array": [json_sample(), [True, False, None], []],
              "string": "caf\u00e9 / \u65e5\u672c / \U0001f680", "number": -123.5,
              "boolean": True, "null": None}
    if kind not in values:
        return sample_problem(404, "Unknown JSON root type")
    return JSONResponse(values[kind], headers=SAMPLE_HEADERS)


@app.get("/samples/json/status/{code}")
async def sample_json_status(code: int):
    if code not in SAMPLE_STATUSES:
        return sample_problem(400, "Choose a documented sample status")
    if code >= 400:
        response = sample_problem(code, f"Synthetic HTTP {code}")
        if code in {429, 503}:
            response.headers["Retry-After"] = "1"
        if code == 401:
            response.headers["WWW-Authenticate"] = 'Bearer realm="synthetic-sample"'
        return response
    return JSONResponse({"status": code, "result": json_sample()}, status_code=code, headers=SAMPLE_HEADERS)


@app.delete("/samples/json/no-content")
async def sample_no_content():
    return Response(status_code=204, headers=SAMPLE_HEADERS)


@app.get("/samples/json/delay/{milliseconds}")
async def sample_json_delay(milliseconds: int):
    if not 0 <= milliseconds <= 3000:
        return sample_problem(400, "Delay must be between 0 and 3000 milliseconds")
    await asyncio.sleep(milliseconds / 1000)
    return JSONResponse({"delay_ms": milliseconds, "result": json_sample()}, headers=SAMPLE_HEADERS)


@app.get("/samples/json/large/{count}")
async def sample_json_large(count: int):
    if not 0 <= count <= 1000:
        return sample_problem(400, "Count must be between 0 and 1000")
    return JSONResponse({"count": count, "items": [{"index": i, "data": json_sample()} for i in range(count)]},
                        headers=SAMPLE_HEADERS)


@app.get("/samples/json/tokens")
async def sample_json_tokens():
    # Raw tokens exercise Format/Pretty's preservation of duplicate keys, order and spelling.
    return Response(r'{"z":1e+9,"a":-0.00,"a":2,"huge":123456789012345678901234567890,'
                    r'"escaped":"\u0061\/b","values":[true,false,null,{"nested":[1,2,3]}]}',
                    media_type="application/json", headers=SAMPLE_HEADERS)


@app.get("/samples/json/malformed")
async def sample_json_malformed():
    return Response('{"nested":{"values":[true,null,]}}', media_type="application/json", headers=SAMPLE_HEADERS)


XML_CATALOG = '''<?xml version="1.0" encoding="UTF-8"?>
<catalog xmlns="urn:easypost32:sample" revision="1">
  <!-- Synthetic XML for colourising; no external resources. -->
  <item id="alpha" enabled="true"><name>caf\u00e9 / \u65e5\u672c / \U0001f680</name>
    <price currency="GBP">12.50</price><tags><tag>one</tag><tag>two</tag></tags>
    <note>Escaped &amp; &lt; &gt; &quot; &apos;</note><optional />
    <source><![CDATA[if (a < b && b > 0) { return "sample"; }]]></source>
  </item>
</catalog>
'''


@app.api_route("/samples/xml/catalog", methods=["GET", "HEAD"])
async def sample_xml_catalog():
    return Response(XML_CATALOG, media_type="application/xml", headers=SAMPLE_HEADERS)


@app.get("/samples/xml/namespaces")
async def sample_xml_namespaces():
    return Response('''<?xml version="1.0" encoding="UTF-8"?>
<s:Envelope xmlns:s="http://www.w3.org/2003/05/soap-envelope" xmlns:m="urn:easypost32:sample">
  <s:Body><m:Result ok="true"><m:Value>42</m:Value><m:Empty /></m:Result></s:Body>
</s:Envelope>
''', media_type="application/soap+xml", headers=SAMPLE_HEADERS)


@app.get("/samples/xml/status/{code}")
async def sample_xml_status(code: int):
    if code not in {400, 404, 500}:
        code = 400
    return Response(f'<?xml version="1.0"?><error status="{code}"><message>Synthetic HTTP {code}</message></error>',
                    status_code=code, media_type="text/xml", headers=SAMPLE_HEADERS)


@app.get("/samples/xml/malformed")
async def sample_xml_malformed():
    return Response('<catalog><item enabled="true">Unclosed item</catalog>',
                    media_type="application/xml", headers=SAMPLE_HEADERS)


def run_server(listener, ready_event, cert=None, key=None, crl=None):
    import uvicorn
    # Capture-limit tests intentionally close sockets while a stream is active.
    logging.getLogger("asyncio").setLevel(logging.CRITICAL)
    app.state.crl_bytes = Path(crl).read_bytes() if crl else b""

    class ReadyServer(uvicorn.Server):
        async def startup(self, sockets=None):
            await super().startup(sockets=sockets)
            if self.started:
                ready_event.set()

    config = uvicorn.Config(app, host="127.0.0.1", log_config=None, log_level="critical",
                            access_log=False, lifespan="off", http="h11", ws="none",
                            ssl_certfile=cert, ssl_keyfile=key)
    try:
        ReadyServer(config).run(sockets=[listener])
    finally:
        listener.close()
