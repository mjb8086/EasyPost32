# Native collection format, version 1

Files use the `.dp32.json` suffix and UTF-8 JSON. The top-level object contains
required fields `format`, `version`, `id`, `name`, `variables` and `items`.
`format` is `EasyPost32.collection`; `version` is the integer `1`.

Slice 6 adds optional `description` (text) to collections and folder/request
items, plus optional collection `compatibilityNotes` (at most 100 text entries,
each 1–1024 UTF-8 bytes). Empty optional fields are omitted. Generated notes
describe omitted features without storing imported script source, auth helper
values or saved responses. They survive native save/reopen so subsequent
Postman exports still show the original limitations. Descriptions are retained
as plain text metadata, without rendering markup or a description editor.
Files without these additions remain valid; older Slice 5 binaries reject
the new fields rather than silently losing them. The version remains 1 because
the additions are optional and preserve all existing field semantics.

```json
{
  "format": "EasyPost32.collection",
  "version": 1,
  "id": "example-collection",
  "name": "Example",
  "variables": [
    { "name": "baseUrl", "value": "http://127.0.0.1:8080", "secret": false },
    { "name": "token", "secret": true }
  ],
  "items": [
    {
      "id": "folder-1",
      "name": "Requests",
      "type": "folder",
      "items": [
        {
          "id": "request-1",
          "name": "Inspect",
          "type": "request",
          "request": {
            "method": "POST",
            "url": "{{baseUrl}}/inspect",
            "headersText": "Content-Type: application/json\r\nAuthorization: Bearer {{token}}",
            "body": "{\r\n  \"example\" : true\r\n}\r\n",
            "verifyTls": true
          }
        }
      ]
    }
  ]
}
```

`items` arrays preserve sibling ordering. A folder has `id`, `name`, `type:
"folder"` and `items`; it cannot contain a `request` property. A request has
`id`, `name`, `type: "request"` and `request`; it cannot contain child `items`.
Every identifier is a nonempty string of at most 128 bytes and is unique across
the collection and all descendants. Names are nonempty strings. New and
duplicated items receive fresh identifiers, including all duplicated children.
The UI can reorder requests and move them between folders by dragging within a
collection. Moves retain the request's identifier and exact content; the new
parent and sibling order are saved in the existing `items` arrays.

The request object contains exactly `method`, `url`, `headersText`, `body` and
`verifyTls`. Supported methods are GET, POST, PUT, PATCH, DELETE, HEAD and OPTIONS.
URLs, header source and body are strings. Header source is retained verbatim,
including repeated headers and incomplete lines, so unfinished edits can be
saved. It is parsed and validated when sending. Body text is never JSON-parsed,
reformatted or re-serialized before transmission. `verifyTls` is a required
boolean and controls both certificate-chain and hostname checks. New requests
default to true; reopening retains an explicitly saved false setting and its
visible warning.

The reader rejects unknown fields, unknown versions, duplicate JSON keys,
duplicate identifiers, invalid UTF-8, embedded NUL text, incorrect field types,
files over 32 MiB, more than 10,000 items, folders deeper than 32 item levels,
and more than 1,000 variables. Empty collections and folders are supported.
Validation completes before an existing document is replaced. Save applies the
same validation, writes a unique temporary file beside the destination, flushes
and closes it, then uses Windows replacement/rename. Failed saves report an
error; locked-file tests verify that the previous complete file is retained.
Successful replacement removes the temporary file; failure cleanup is attempted.
An abrupt process or OS
failure may leave an unused `.dp32-*.tmp` file; these are never loaded as a
collection automatically. Filesystem/network-share durability beyond Windows'
replacement guarantees is not promised.

Responses, jobs, selection/expansion state and history are not collection data.
Collection names are independent of file names; rename the tree root to change
the stored collection name. Closing a modified document offers Save, Discard
or Cancel through the normal MFC document workflow.

## Variables and secrets

Variable names are case sensitive and consist of 1–64 ASCII letters, digits,
dots, underscores or hyphens. Duplicate names are rejected. Each row requires a
boolean `secret`. Ordinary rows require `value`; secret rows must omit `value`.
Native files containing a value on a marked secret row are rejected.

Use `{{name}}` in a URL, header source or raw body. Expansion scans the original
source once at Send, into a separate snapshot. Missing names, malformed braces,
empty required secret values and nested placeholders in used values fail before
starting a worker. There is no escape syntax or recursive expansion. Variable
values inserted into URLs/headers may not contain CR, LF or NUL. Body values can
contain CR/LF. Substitution performs no URL encoding: encode query/path values
explicitly when needed. Expanded fields are limited to 32 MiB each.

Marked values remain in memory for this application session/document. Saving
omits them without changing the live values. Reopening leaves them empty and
requires re-entry before a request that uses them can be sent. This is not
encrypted secret storage or Windows Credential Manager integration.

**Ordinary variables, URLs, headers and bodies are plaintext in saved files.**
Marking a variable secret cannot protect a credential separately typed into a
literal header or body. Use secret placeholders and inspect files before sharing.
The editor and Variables dialog disclose the plaintext behavior. The Variables
dialog edits one value per row; its text field is single-line and masks secret
values. Multiline ordinary values can be authored in the JSON file if needed.

## Local history

Record History on the toolbar or Collection menu controls a global session-only
setting, initially on. Each collection retains its own history entries. When
recording is off, all History tabs and Collection > Collection History are disabled;
open History pages return to Request. Disabling preserves existing entries,
discards capture for pending sends, and cancels pending history resends. New
collections inherit the setting. It records completed sends while their collection
remains open and recording stays enabled. There is no automatic replay. The history page
is a native resizable `CListCtrl` in report mode, with full-row selection, grid
lines, draggable column headers and newest-first rows.

For recorded requests, the session retains immutable copies of the authored
template, resolved sent draft and captured response. Selecting a row shows the sent URL, HTTP
status/transport error, timing, request headers/body and response headers/body.
These read-only tabs do not update the collection editor. Binary/non-UTF-8
response bodies show a safe placeholder. Display-only line-ending conversion
does not alter the actual retained or resent bytes.

**Resend** composes the captured resolved draft directly, without looking
up current collection variables or using later editor changes. Its original TLS
validation setting is retained, with a visible warning if it was disabled. The
background worker has Cancel and duplicate-send suppression. Completion adds a
separate top row with the new response, leaving the original unchanged.
Switching tabs preserves a pending resend; disabling recording, clearing history
or closing its collection cancels the resend safely.

**View Request** replaces the selected request's method, URL, headers, raw body
and TLS setting with the retained authored template. Its tree name/identity and
position are kept. Unsaved request edits require confirmation; pending requests
cannot be replaced. Request then shows the captured historical response labelled
with its timestamp. A subsequent normal Send replaces that recorded response.
**Duplicate** resolves the retained template with current collection variables
and stores those literal values in a newly identified, unsaved tree request.
It inserts beside the selected request, inside a selected folder, or at the root.
No response is invented for this new request. Resolution failures leave the
collection untouched. Resolved credentials in literal headers/bodies will be
saved in plaintext with the collection, as the History page explains.

Full details are kept **only for this application session**, not encrypted or
persisted. They may contain resolved secret values, cookies, headers and bodies;
the page discloses this before recording. At most 64 MiB of authored request,
resolved request and response text/binary buffers is retained per collection, releasing the
oldest snapshots first while keeping their metadata. Active sends/selected
views have their own working memory. Metadata-only rows loaded from disk, or
whose details were released, clearly say so and cannot be viewed as requests,
duplicated or resent. Thus an old
metadata file cannot reconstruct historical request/response details.

Each file is `%LOCALAPPDATA%\EasyPost32\history\<collection-key>.json`, with `format:
"EasyPost32.history"`, `version: 1`, and an `entries` array. At most the newest
500 entries remain per collection. The key is the SHA-256 hash of the collection
ID, preventing path characters in IDs from escaping the history directory.
Save As retains the collection ID and its history association. Independently
opened copies with the same ID have separate session buffers but refer to the
same persisted metadata file. The former global `history.json` is left untouched
and is never loaded or guessed into a collection. Each entry contains exactly:

- `timestamp`: UTC `YYYY-MM-DDTHH:MM:SSZ` at Send;
- `method`: supported HTTP method;
- `url`: scheme/host/port only, or `[endpoint omitted]`;
- `status`: HTTP status or zero if no HTTP response;
- `elapsedMs`: elapsed milliseconds;
- `transportError`: boolean, without diagnostic contents.

User information, URL paths, queries and fragments are omitted because they may
contain tokens. The entire endpoint is omitted for any collection containing a
marked secret variable, including secrets used to build a hostname. Invalid or
oversized origins are also omitted. Request/response headers, bodies, credential
values, variable names/values and full URLs are never fields in the on-disk
history file. Runtime snapshot pointers and row identities are not serialized. The store
sanitizes URLs again at its write boundary. Literal hostnames that a user types
literally can still be visible as metadata. History is plaintext local metadata,
bounded and atomically replaced. Clear History empties this collection's memory and disk;
it does not promise forensic erasure of filesystem backups or old disk blocks.

History is loaded when its collection's History tab is opened or its first send
with global recording enabled, and is never a startup
dependency. Errors leave visible entries intact and can be cleared in the
page. A normal send's history write failure disables global recording and reports the problem without
discarding the HTTP response. If saving a history Resend fails, its actual new
response remains inspectable as an unsaved result until another row is selected
or the collection is closed. Existing rows and the previous file remain intact.
GUI tests override `LOCALAPPDATA` in their private
child process, so they never modify the developer's real history.
