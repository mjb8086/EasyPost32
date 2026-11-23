# Local JSON and XML testing on Windows

The development API is in `tests/LocalHttpServer/fixture.py`. It uses the same
FastAPI/Uvicorn environment as the integration tests. EasyPost32 itself does not
start a server or need Python.

Run these commands in **PowerShell**, from the directory containing
`EasyPost32.slnx` (the inner `EasyPost32` directory under the Git root).

## Prepare or reuse the environment

If you already ran `tests/SetupHttp.ps1`, reuse that environment. Call its Python
directly; activating it or running `Activate.ps1` is unnecessary.

For a fresh Python-only setup, install Python 3.13 and run:

```powershell
python --version
if (-not (Test-Path .\build\test-venv\Scripts\python.exe)) {
    python -m venv .\build\test-venv
}
.\build\test-venv\Scripts\python.exe -m pip install -r .\tests\LocalHttpServer\requirements.txt
```

The checked-in requirements pin all dependencies. No additional packages are
needed for the new API/tests. Setup can download packages; normal execution
works offline. To restore native dependencies and Python together, use the
existing `powershell.exe -NoProfile -File .\tests\SetupHttp.ps1` instead; that
combined setup also requires Visual Studio's C++ toolchain and vcpkg.

## Start the API

```powershell
.\build\test-venv\Scripts\python.exe -m uvicorn fixture:app `
    --app-dir .\tests\LocalHttpServer --host 127.0.0.1 --port 8080 `
    --no-access-log --log-level warning --http h11 --lifespan off
```

Leave the terminal open. The server listens only on loopback, without reload or
access logging. Stop it with **Ctrl+C**. Swagger/ReDoc pages are disabled; use
the collection and route tables below. In a second terminal, verify readiness:

```powershell
Invoke-RestMethod http://127.0.0.1:8080/ready
Invoke-RestMethod http://127.0.0.1:8080/samples/json/types | ConvertTo-Json -Depth 20
```

The first command prints `ready`. If port 8080 is occupied, choose another port
in the server command and change the collection's `baseUrl` to match.

## Open the collection and try the editor

1. Launch a built EasyPost32 executable, such as `x64/Debug/EasyPost32.exe`.
2. Use **File > Open** to open
   [sample-api.dp32.json](../tests/Fixtures/sample-api.dp32.json). This is a native
   collection; use Open rather than Postman import.
3. Under **Request > Collection Variables**, check that `baseUrl` is
   `http://127.0.0.1:8080`. The `message` variable is synthetic sample text.
4. Select any request and press **Send** or **Ctrl+Enter**.

There are **39 requests: 34 JSON and five XML**. They work in any order. Mutation
verbs are **stateless previews**: they return submitted data and samples without
creating, replacing, patching or deleting persistent resources. Request names
and descriptions explain expected statuses.

- Send **Nested JSON: all types**, then compare response Raw and Pretty.
- Change some indentation in **POST JSON**, press Format JSON, undo once with
  Ctrl+Z, then Send.
  Formatting is explicit; Send uses the current authored text.
- Try **Duplicate keys and numeric tokens**. Pretty should preserve both `a`
  keys, member order, exponent spelling, negative zero and string escapes.
- Try **Malformed JSON response**, then Pretty: the status bar reports a parse
  position and Raw stays available. **Malformed JSON request** also exercises
  request formatting errors and a real JSON HTTP 400 response when sent.
- Send **Slow JSON** to see Sending/Done, or press Cancel/Esc. The delay is two
  seconds; cancellation details appear in the response pane.
- Send an HTTP 4xx/5xx case. Its error body remains visible as an HTTP response.
  The synthetic 401 does not require an account or a real token.
- Try the XML catalogue/envelope. Tags, attributes, strings, comments and CDATA
  should be coloured. XML Pretty/validation is unavailable; malformed XML is
  intentionally displayed as source.

## JSON route reference

JSON responses use `application/json`, or `application/problem+json` for errors.
HEAD and 204 have no body. OPTIONS has a JSON body and an Allow header.
TRACE and CONNECT are outside the methods supported by this client.

| Method | Path | Purpose |
| --- | --- | --- |
| GET, POST, PUT, PATCH, DELETE, HEAD, OPTIONS | `/samples/json/methods` | Method preview, repeated query values, nested samples and submitted JSON. POST returns 201 with Location; others return 200. |
| GET | `/samples/json/types` | Every JSON type in nested objects/arrays, mixed arrays, empty values, Unicode and escaped strings. |
| GET | `/samples/json/roots/{kind}` | Root object, array, string, number, boolean or null. Unknown kinds return 404. |
| GET | `/samples/json/status/{code}` | 200, 201, 202, 400, 401, 403, 404, 409, 422, 429, 500 or 503. Other codes return 400. |
| DELETE | `/samples/json/no-content` | HTTP 204 with no body or Content-Type. |
| GET | `/samples/json/delay/{milliseconds}` | Delayed nested JSON; 0 through 3000 ms. |
| GET | `/samples/json/large/{count}` | Array of nested samples; 0 through 1000 entries. |
| GET | `/samples/json/tokens` | Raw valid JSON with duplicate keys, huge integer, numeric spellings and escapes. |
| GET | `/samples/json/malformed` | HTTP 200 with deliberately invalid JSON for Pretty/error testing. |
| POST, PUT, PATCH (also other existing fixture methods) | `/json-echo` | Exact raw echo, including malformed JSON, with a `+json` response type. |

For `/samples/json/methods`, POST/PUT/PATCH require a UTF-8 JSON body and JSON
Content-Type; DELETE accepts an optional body. Any JSON root type is accepted.
Bodies are limited to 1 MiB; invalid input gives a safe JSON 400, wrong
Content-Type gives 415, and oversized input gives 413. Parsed numbers must be
representable by Python's JSON encoder; non-finite values are rejected.
GET/HEAD/OPTIONS need no request body. Out-of-range count/delay values give 400.
The existing raw echo route skips parsing and these preview limits.

Samples include both booleans, null, positive/negative/decimal/exponent numbers,
empty strings/objects/arrays, strings with escapes and Unicode, nested objects
inside objects, arrays of objects, arrays of arrays and mixed-type arrays.
Repeated object keys in the token example intentionally test source preservation.

The supplied request bodies are indented. The current variable resolver treats
unmatched `}}` as a delimiter error, including adjacent closing braces in compact
nested JSON. If you paste compact nested JSON, use Format JSON before Send to
separate closing braces. This is an existing application limitation; responses
are not variable-expanded, so compact/duplicate-key response examples still
exercise Pretty directly. Keep `message` as simple text without JSON quotes or
newlines: variable substitution is textual and does not JSON-escape values.

## XML route reference (five paths total)

These routes share `fixture.py` with the JSON API. The existing echo path counts
toward the limit of five XML paths.

| Method | Path | Purpose |
| --- | --- | --- |
| GET, HEAD | `/samples/xml/catalog` | `application/xml`: declaration, attributes, nesting, namespace, comment, CDATA, escaped entities, Unicode and an empty tag. |
| GET | `/samples/xml/namespaces` | `application/soap+xml`: namespace-prefixed envelope and values. |
| POST, PUT, PATCH (also other existing fixture methods) | `/xml-echo` | Exact raw echo with `application/soap+xml` response; no XML parsing or entity resolution. |
| GET | `/samples/xml/status/{code}` | `text/xml` body for 400, 404 or 500; other numeric codes return 400. |
| GET | `/samples/xml/malformed` | Deliberately mismatched tags for source-colouring inspection. |

GET catalogue/envelope shows XML without a request body. An empty GET to the raw
XML echo route has an empty response, since it only echoes submitted bytes.

## Automated checks

The Python checks start real Uvicorn on an available loopback port, wait for
readiness, and stop it even on failure. A manually running server is unnecessary.
Collection checks send all 39 requests in reverse order, verify statuses/media
types and confirm exact raw echoes. No extra test framework is required.

```powershell
.\build\test-venv\Scripts\python.exe -m unittest discover -s tests -p 'test_sample*.py' -v
```

For production libcurl, native collection loading/round trips and GUI regressions:

```powershell
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Release
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release -SkipBuild -Screenshot .\build\sample-api-release.png
```

The GUI suite needs the application built in the chosen configuration. Omit
`-SkipBuild` to build it first. The screenshot option exercises the visible GUI
path, including native menu help, and saves synthetic captures under `build`.

Alternatively, `tests/TestGuiHttp.ps1 -Configuration Debug -SkipBuild -Manual`
launches a manual GUI with private HTTP and test-TLS fixtures. Set `baseUrl` to
the HTTP address printed by that runner; it changes each run. Closing that GUI
stops its fixtures. The standalone Uvicorn command above serves HTTP only; TLS
certificate/error tests remain in the existing integration harness.

## Verification recorded for this addition

- The existing Python 3.13 environment passed **15 Python tests**, including all
  39 collection requests over real loopback HTTP in reverse order.
- Full x64 Debug and Release solution builds passed. Both configurations passed
  **92 native checks**, including sample collection loading, round trips,
  variable resolution and request-header composition.
- The Release GUI regression suite passed **215 checks** using the screenshot
  command above. A run without screenshots hit the existing hidden-window menu
  help timing check; the documented visible GUI path passed.
- Offline Postman export schema checks and whitespace checks passed. The
  standalone Uvicorn command was started independently and served readiness,
  JSON and XML successfully before its process was cleaned up.
