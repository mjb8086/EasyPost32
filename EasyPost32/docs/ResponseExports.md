# Response navigation and exports

The response body has a **go to** line-number field and **Go to** button next to
the Raw/Pretty selector. Enter or the button jumps to a one-based line in the
currently displayed text. Binary placeholders have no source lines to navigate.

**Request > Response** exports the selected request's completed response:

- **Export Body** writes the exact captured bytes, including binary data and
  empty bodies. Pretty mode does not change the exported content. The suggested
  extension follows the response MIME type, with `.txt`/`.bin` fallbacks.
- **Export Headers** writes the captured final response header block, retaining
  its status line, repeated headers, and line endings.
- **Export HAR** writes a UTF-8 HAR 1.2 file with exactly one entry for the final
  transfer. It includes the supplied request headers and body, response headers
  and captured body, status, timestamp, and libcurl timing measurements. Binary
  response content uses Base64. Binary request bodies use a custom `_bodyBase64`
  field because HAR has no standard binary request-body encoding.

Exports contain the captured content, including any credentials, cookies, secret
variable substitutions, and URL parameters. The sent snapshot is independent of
later editor changes and is available with history recording off. Export is an
explicit local save; automatic disk history still contains sanitized metadata.
Session-only recorded responses opened through View Request can also be exported.

HTTP 4xx/5xx responses can be exported. A transport failure after receiving an
HTTP status can export its captured partial content; HAR marks it `_incomplete`
and includes `_error`. A connection failure with no HTTP response cannot export.
Commands are disabled while sending and when no response exists.

HAR limitations: earlier redirect hops are not retained. The entry describes the
final effective method, URL, and body; `_redirectCount` and `_totalElapsedMs`
describe the overall operation. Request headers contain supplied fields rather
than libcurl-generated defaults; their wire size is unknown (`-1`). Cookies are
retained in header strings but not separately parsed. TLS verification state is
included as `_tlsVerificationEnabled`. Header bytes that are not UTF-8 become
replacement characters in JSON; the separate headers export preserves bytes.
Content-Encoding compression is not decoded for export: the body contains the
bytes captured by the HTTP client, with the original encoding header retained.

Format reference: [HTTP Archive 1.2 specification](https://github.com/ahmadnassri/har-spec/blob/master/versions/1.2.md).
