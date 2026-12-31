# EasyPost32 — native Windows HTTP client

For the local JSON/XML API, sample collection and Windows Python setup, see the
[testing guide](docs/TestingGuide.md).

This project uses C++20, MFC document/view and classic MDI child windows.
Each collection has a separate `CCollectionDoc` and `CCollectionFrame`, with a
native splitter between a request tree (`CCollectionView`) and an editor
(`CRequestEditor`), plus a second splitter above the response (`CResponseView`).
The right pane has **Request** and **History** tabs. Request keeps the editor
and response together; History belongs to that collection and keeps the tree visible.
The main frame has native menus, an icon toolbar and a status bar. Toolbar
buttons are ordered Save Collection, Open Collection, New Collection, then a
separator and Cascade, followed by a **Record History** toggle. Hover over a button to see its tooltip.
Save applies to the active collection, prompting for a path when it is new.
One collection opens at startup; Ctrl+N creates another.

**File > Recent** lists the eight most recently opened or saved collection files,
newest first. Choose an entry to open it or activate its existing collection window.
The native menu supports numbered keyboard shortcuts. Failed opens and saves are
not added; selecting a stale or invalid recent file reports the normal open error
and removes that entry. New unsaved collections and imports/exports are not listed.
The list stores UTF-8 file paths only in
`%LOCALAPPDATA%\EasyPost32\recent-files.json`, using an atomic replacement.
It does not add files to Windows shell history or reopen files at startup. If this
optional preference file is unreadable or unwritable, the application remains usable
with a session list. File paths in this preference file are plaintext.
Run `powershell -NoProfile -File tests\SmokeMdi.ps1 -RecentOnly` for focused checks.

**Help > About EasyPost32** shows the postbox icon, Software4Casuals attribution,
official website and GitHub links, and separate read-only **Release Notes** and **GPLv3 Licence**
tabs. The smaller author credit reads "MADE WITH MELLOW ENTHUSIASM BY MJB".
The repository-root `RELEASE_NOTES.txt` (UTF-8) and existing `LICENSE` are compiled
directly into the executable as resources. Edit the text and build normally to
update About; neither file is needed alongside the shipped executable. Opening
About works offline; activating either link opens the default browser.
Run `powershell -NoProfile -File tests\SmokeMdi.ps1 -AboutOnly` for focused checks.

Each collection starts with two requests with empty URLs/bodies and a default
`Content-Type: application/json` header. Edit GET, POST, PUT, PATCH,
DELETE, HEAD or OPTIONS, a URL, ordered header lines, and a raw multiline body.
Changes are retained when switching requests. Each document owns its own
plain-C++ `RequestDraft` values, with UTF-8 text and explicit conversion at
the Windows UI boundary. Repeated headers and unfinished header lines remain
editable source text; raw bodies are never automatically reformatted.

Request and response bodies use native Scintilla/Lexilla controls. JSON keys,
strings, numbers and literals are coloured when the corresponding request or
response has a JSON Content-Type (including `+json` types and charset parameters).
Incomplete JSON remains editable. Each response follows its own headers.
XML bodies also receive syntax colouring for tags, attributes, strings,
comments, entities and CDATA. This recognises `application/xml`, `text/xml`
and `+xml` types with optional charset parameters. Colouring leaves XML source
unchanged and does not expand entities or fetch external content.

Both main body panes show line numbers starting at 1 for JSON, XML and plain
text. The gutter grows and shrinks with the line count and follows the text
currently displayed, including response Raw/Pretty changes. Line numbers are
display-only and are not included in copied, saved or transmitted body text.

The request body selector offers `application/json`, `text/plain` and
`application/xml`. It updates the existing Content-Type header and
preserves other header lines. Explicit selection consolidates duplicate
Content-Type headers. Manual header edits update the selector. Existing absent,
custom or conflicting headers show **None / Custom (edit headers)** and stay
unchanged until edited or a preset is explicitly chosen. Imported and reopened
requests retain their original headers. The selector does not change `Accept`.

**Format JSON** explicitly applies two-space indentation to the request body
as one undoable edit. It preserves property order, duplicate keys, numeric
spellings, string escapes and `{{variables}}`; no variable values are resolved.
Malformed JSON remains untouched with a line/column diagnostic in the main
window's status bar. Formatting
changes whitespace only, retains CRLF when present (otherwise LF), and does not
repair syntax. It is limited to 32 MiB input/output and 128 nesting levels.
Send always uses the current editor text without automatic formatting.

The response selector starts in **Raw** and offers **Pretty** for JSON responses.
Each collection window remembers your choice across request selections and sends
until that window is closed. Non-JSON or invalid JSON responses use Raw without
clearing a Pretty preference for the next valid JSON response.
Pretty is a read-only formatted copy; Raw restores the exact captured text.
Headers, transfer sizes, history snapshots and the original body are unchanged.
Invalid JSON cannot be prettified and remains available in Raw, with the error
shown in the main status bar.

Scintilla and Lexilla are pinned through the existing vcpkg baseline. Run
`tests\SetupHttp.ps1` once to restore dependencies after updating the manifest.
MSBuild copies their two DLLs and licence notices beside the executable; include
those files when distributing the application. The Release DLLs total about
1.85 MiB (Scintilla 5.6.7 and Lexilla 5.4.6). XML colouring uses the included
XML lexer without another dependency. Formatting and response Pretty remain
JSON-only; XML validation and formatting are not implemented.

**Collections can now be saved as versioned `.dp32.json` files.** File > Open,
Save and Save As use native Windows file dialogs. Modified documents prompt to
save on close. Nested folders and requests retain their names, order, method,
URL/header/body source and TLS setting across reopen. Responses are never saved
in collection files.
An asterisk in a collection window's title indicates unsaved changes. Request
names in the tree also show an asterisk when their content differs from the
last saved state; newly added and imported requests are marked until saved.
Reverting request edits clears its marker, and a successful collection save
clears all markers. These indicators are display-only, never part of saved names.
Send snapshots the current request and runs libcurl on a worker. The response
pane displays HTTP status, elapsed milliseconds, received/sent body bytes,
redirect count, final response headers and the unformatted UTF-8 body. Binary
or invalid UTF-8 content gets a safe placeholder. HTTP 4xx/5xx responses retain
their normal status and body; transport failures and partial responses are
identified separately. Request/response bodies and credentials are never written
to the history file. Enabled history recording retains full details
in session memory for inspection and resend.

Use Send, **Enter in the URL field**, or **Request > Send (Ctrl+Enter)**;
**Cancel (Esc)** interrupts a pending transfer. Each request has its own
pending/result state; repeated Send is blocked until that request completes.
Other requests and collections remain usable.
The main status bar follows the selected request: **Sending...** during a
transfer, **Cancelling...** while cancelling, and **Done** on completion.
HTTP and transport errors remain detailed in the response pane. Formatting
notices and request-selection prompts also use the status bar; menu and toolbar
help temporarily replace that text and restore it afterwards.
Edits made while sending affect the next Send; the displayed response belongs
to the last Send. Tab/Shift+Tab traverse tree, editor and response controls;
F6/Shift+F6 switch those three panes.

**Verify TLS certificate and hostname** is checked by default for each request.
Unchecking it is an explicit override, shown by a warning beside the checkbox and on
the resulting response. This setting is locked during its pending transfer;
re-enabling it does not hide the warning on an earlier unverified response.
Timeouts remain 5 seconds to connect and 30 seconds total. Closing a collection
cancels its jobs without waiting on the UI thread. Exiting cancels and joins
remaining workers before libcurl cleanup; OS DNS/TLS calls can briefly delay
process exit before observing cancellation.

Double-click a request in the tree to rename it in the name-only dialog. The
HTTP method prefix and unsaved marker are separate display text; change the method
using the Request view's method selector. Double-clicking folders retains normal
expand/collapse behavior. Cancel leaves the request unchanged.
Run `powershell -NoProfile -File tests\SmokeMdi.ps1 -TreeRenameOnly` for focused
rename, method-preservation, dirty-state and save/reopen checks.

The Request menu can create folders/requests, rename the selected item (F2),
duplicate subtrees, delete items, and move siblings up/down. Select a folder to
create children inside it, or select the root to create top-level items. Rename
the root to change the collection's stored name. Drag a request above or below
another row to reorder it; drop on the middle of a folder to move it inside.
Dropping on the collection root or the empty space below the tree appends at the
top level. An insertion line or folder highlight shows the destination. Hover
over a collapsed folder to expand it, or near the tree's top/bottom edge to scroll.
Escape, right-click, or dropping outside the tree cancels. Moves preserve request
IDs, edits and response/pending-send state, and are saved with the collection.
Dragging currently moves requests within one collection. Dragging folders or
moving requests between separate collection windows is not supported.

Request > Collection Variables edits case-sensitive `{{name}}` placeholders.
They resolve only in a Send snapshot of the URL, headers and raw body. Missing
names, duplicate definitions, malformed placeholders, nested substitutions and
empty required secrets fail before starting HTTP work. No automatic URL encoding
or JSON formatting occurs. **Marked secret values stay in memory and are omitted
on save; reopening requires re-entry.** Ordinary variables, headers and bodies
are saved as plaintext, as disclosed in the editor and Variables dialog.

The **History** tab (also Collection > Collection History) uses a native report table, with newest results
at the top and columns for UTC time, method, endpoint, result, elapsed time and
detail availability. Select a row to inspect its sent URL, request headers/body
and response headers/body in read-only tabs. **Resend** sends the captured
resolved snapshot (including its original TLS setting) on a background worker,
then adds and selects a new top row without changing the original or any
collection editor. Cancel send interrupts the worker. Switching tabs keeps a
resend running; clearing history or closing its collection cancels it safely.

**View Request** restores the historical authored template into the selected
tree request, keeping its name and position, and opens Request. Unsaved request
edits require explicit confirmation before replacement. The captured response
is shown as **Recorded response** with its timestamp; it is not a new send.
**Duplicate** resolves the retained template using the collection's current
variables, creates a new request beside the selection (or in the selected folder),
and opens it in Request. The duplicate stores literal resolved values, including
any credentials; saving the collection writes those literal headers/bodies in plaintext.
Unresolved variables leave the collection unchanged and report the problem.

The toolbar's **Record History** toggle and **Collection > Record History** control
recording globally for this session, initially on. When off, every collection's
History tab is greyed and unavailable; any open History page returns to Request.
Existing entries are retained and become available when recording is enabled again.
Turning recording off discards capture for pending collection sends and cancels
pending history resends; enabling it again does not retroactively record those sends.
New collections inherit the current global setting. History remains separate for
each collection. Up to 500 sanitized metadata entries are
saved per collection under `%LOCALAPPDATA%\EasyPost32\history\<collection-key>.json`; each file contains no
paths, queries, user info, headers, bodies or credentials. Secret-bearing
collections omit the endpoint entirely. Full snapshots are **session-only** and
may contain credentials; the History tab discloses this. Both authored templates
and captured sends are retained with responses. Detail buffers have a 64 MiB
budget per collection, releasing the oldest details while retaining their metadata.
Rows from previous launches, or with released details, say **Metadata only** and
cannot be viewed as requests, duplicated or resent. Clear applies only to this
collection's table and session details. Closing a
pending collection cancels its work without retaining its response in history.
See [the format and privacy contract](docs/CollectionFormat.md#local-history).
The former global history file is left untouched and is not loaded or reassigned
to a collection. Collection identity determines its metadata file, so Save As
retains that identity and associated metadata.

Run `tests\TestGuiHttp.ps1 -HistoryOnly` for focused tab, action and isolation checks.

Collection history verification (2026-11-29): x64 Debug and Release solution builds
passed. Each configuration passed 95 native tests, four offline Postman schema
checks, and 78 collection/history GUI checks. Debug regression runs also passed
65 editor/MDI checks, 66 tree-drag checks, and 33 import/export checks (plus the
GUI Postman export's offline schema check). The Release output was isolated in
`build\verify-history-release` because the normal Release executable was running.
The full combined GUI suite was not revalidated; these were focused runs. The
new layout was inspected at the current display scale; moving between monitors
with different DPI remains a manual check.

**File > Import** opens Postman Collection v2.1 JSON and OpenAPI 3.0/3.1 JSON as
independent, unsaved collections. **File > Export Postman v2.1 JSON** exports
the active collection. Both show a scrollable compatibility report with
Continue/Cancel; unsupported-feature notes survive native save/reopen and are
shown before later export. Postman raw bodies and supported fields round-trip;
OpenAPI imports operations, applicable servers, scalar parameters and explicit
JSON examples, including common local references. Scripts are never executed;
external references/example values are never fetched. Marked secret variables
are omitted from Postman export. Review [the exact supported mapping and
limitations](docs/Interoperability.md), especially omitted auth helpers/body modes,
blank OpenAPI parameters/bodies, URL encoding and plaintext ordinary fields.
The application has no product CLI, server, sign-in, telemetry or startup network
request.

See [Http/README.md](Http/README.md) for HTTP behavior, dependency setup, the
single-command integration tests and their loopback-only TLS fixtures.

## Prerequisites

- Windows 10/11, x64.
- Visual Studio 2026 with Desktop development with C++, the v145 toolset,
  a Windows SDK, and **C++ MFC for x64/x86 (Latest MSVC)**.
- The project uses MFC in a shared DLL. Debug builds require the matching
  development runtime supplied by Visual Studio.
- Build: Visual Studio's bundled vcpkg (or `VCPKG_ROOT`) and restored native
  dependencies. Tests also require Python 3.13. `tests\SetupHttp.ps1` restores
  both once. Running the built application does not require Python.

If MSBuild reports `MSB8041`, close Visual Studio and its related processes,
open Visual Studio Installer, choose Modify for the installation, and select
the MFC component above under Individual components. Its component ID is
`Microsoft.VisualStudio.Component.VC.ATLMFC`. ATL alone is insufficient.
Do not force-close an IDE with unsaved work.

## Build and run

Restore dependencies once before building the GUI or solution. From this
project directory in a Developer PowerShell for Visual Studio:

```powershell
powershell.exe -NoProfile -File .\tests\SetupHttp.ps1
msbuild .\EasyPost32.vcxproj /p:Configuration=Debug /p:Platform=x64 /m /nologo
msbuild .\EasyPost32.vcxproj /p:Configuration=Release /p:Platform=x64 /m /nologo
& .\x64\Debug\EasyPost32.exe
```

To build the whole solution and run standalone HTTP tests:

```powershell
msbuild .\EasyPost32.slnx /p:Configuration=Debug /p:Platform=x64 /m /nologo
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug
```

Normal HTTP test runs use only loopback sockets and work offline after setup.
They build the standalone engine/test target without launching the GUI.
The GUI build references `Http.lib` and deploys matching curl/zlib DLLs next to
the executable. Only x64 builds are supported by the HTTP dependency setup.

Outside a Developer PowerShell, locate MSBuild from the installed Visual Studio:

```powershell
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -property installationPath
$msbuild = Join-Path $installation 'MSBuild\Current\Bin\MSBuild.exe'
& $msbuild .\EasyPost32.vcxproj /p:Configuration=Debug /p:Platform=x64 /m /nologo /verbosity:minimal
```

Build products go into `x64\Debug` or `x64\Release`; intermediate
files go into `build\<platform>\<configuration>` and are ignored by Git.

For debugging, open `EasyPost32.slnx`, select **Debug / x64**, build, and press
F5. A successful build must precede launch: any executable left from the
original Win32 project is not verification of the MFC scaffold.

## Manual Slice 1 acceptance checks

1. Launch under Visual Studio. Check the EasyPost32 title, menu, toolbar,
   status bar, and first empty Collection child.
2. Use File > New Collection or Ctrl+N twice. Confirm separate collection
   titles and independently movable/resizable child windows.
3. Use Window > Cascade and both Tile commands. Select each collection
   through the Window menu and confirm it becomes active. Check Ctrl+F6
   cycles children using the normal MDI keyboard behavior.
4. Close a child with its close button or Ctrl+F4. Confirm the other children
   and main application remain open. Close all children, then create a new one.
5. Resize the application and inspect the menu, toolbar, status bar and child
   text. Check keyboard menu access, and repeat at the intended display scale.
6. Launch while disconnected from the network. Confirm no sign-in, online
   setup or network dependency. The GUI performs no startup HTTP requests.
7. Exit normally, including with multiple empty children still open.

## Native MDI smoke check

`tests\SmokeMdi.ps1` starts a separate application instance and exercises its
real MDI windows through Windows messages. It checks startup, New Collection,
unique child titles, Window menu activation, Cascade/Tile, closing one or all
children, creating another child, and normal exit. The script cleans up only
the instance it starts. It requires Windows desktop access and does not add a
command-line interface to the application.

```powershell
powershell.exe -NoProfile -File .\tests\SmokeMdi.ps1
powershell.exe -NoProfile -File .\tests\SmokeMdi.ps1 -Editor
powershell.exe -NoProfile -File .\tests\SmokeMdi.ps1 -Editor -Executable .\x64\Release\EasyPost32.exe
```

`-Editor` also loads `tests\EditorChecks.ps1`. It verifies all editor fields,
exact Unicode/whitespace round trips, repeated and unfinished headers, bodies
larger than 32 KiB, independent requests/documents, native resizing and splitter
dragging, Tab traversal, F6 pane switching, Enter in the body, and Send disabled
for an empty URL. It does not send any request without the HTTP fixture options.
The test briefly displays its own application instance to exercise focus.

An optional `-Screenshot .\build\editor.png` captures only that application
window with synthetic inputs. Create the output directory first if needed.
These tests use Windows PowerShell's configured script policy. Codex can retain
a scoped command approval for this script to avoid repeated desktop prompts.

`-TreeDragOnly` runs focused tree drag checks using temporary synthetic
collections and real mouse input. It verifies reordering, moves between empty
and nested folders, exact draft preservation, save/reopen, cancellation,
collapsed-folder expansion, edge scrolling and safe closure during a drag.
The loopback variant also checks moving a pending request and retaining its
completed response. Each run restores the pointer and removes its own fixtures.

```powershell
powershell.exe -NoProfile -File .\tests\SmokeMdi.ps1 -TreeDragOnly
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -TreeDragOnly -Configuration Debug
```

## Manual Slice 2 checks

1. Select Request 1, choose POST, and enter a URL, repeated headers on separate
   lines, and a body containing JSON, Unicode, blank lines and trailing spaces.
2. Select Request 2 and edit it differently. Switch back and forth; confirm
   each method, URL, header source and body is restored without formatting.
3. Create a second collection with Ctrl+N. Confirm its requests have empty URLs
   and bodies with the default JSON Content-Type, and editing them does not
   overwrite the first collection.
4. Drag the splitter, resize or maximize the child, and check that fields remain
   accessible. Small windows scroll the form instead of shrinking fields away.
   Check Tab/Shift+Tab through tree, method, URL, headers and body, F6/Shift+F6
   between panes, and Enter inserting newlines in the raw body.
5. Confirm Send is disabled for an empty URL and enabled after entering one.
   Before the first Send, the response pane says Ready and contains no response.
6. Save the collection or choose Discard on the normal unsaved-change prompt.

## Slice 4 GUI integration and manual checks

```powershell
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Debug
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release
# Optional window-only screenshot using synthetic fixture data:
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -SkipBuild -Screenshot .\build\response.png
# Leave fixtures running for manual testing until this GUI instance exits:
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -SkipBuild -Manual
```

The automatic command builds, starts private HTTP/TLS fixtures on ephemeral
loopback ports, drives a separate GUI instance using native Windows messages,
and cleans up that instance, servers and temporary certificates on failure or
success. It includes the MDI/editor regression suite. Desktop access is needed.
There is no test-time dependency restoration, external endpoint or trust-store
change. Manual mode prints the addresses and launches the ordinary GUI without
application command-line arguments.

For manual acceptance, use the printed HTTP address as `<base>`:

1. Maximize the collection child. Send GET `<base>/inspect?literal=%2F+a`;
   inspect status, timing, bytes, raw headers and JSON body. Send POST, PUT,
   PATCH and DELETE to `<base>/inspect` with `Content-Type: application/json`
   and a body containing Unicode, CR/LF, tabs, blank lines and trailing spaces.
   The returned `body_hex` must match the exact UTF-8 input bytes. POST to
   `<base>/echo` to compare the raw returned body directly.
2. Send GET `<base>/status/400` and `/status/500`; status and body should remain
   visible without a transport error. Try the printed refused address and a
   malformed URL; these must show a distinct transport error.
3. Send GET `<base>/delay/3000`. During Sending, edit text, switch requests,
   create/activate another collection and try Send again. The original request
   must execute once, retain its snapshot and update the correct request.
   Repeat with Cancel/Esc, then close a pending child and keep using another.
4. Send GET `<base>/binary`; confirm the safe placeholder. TLS `/ready` using
   the printed untrusted TLS address must fail by default. Explicitly uncheck
   Verify TLS and retry; inspect the editor and response warnings. Re-enable it.
5. Drag both splitters, resize, and inspect response legibility. Check Ctrl+Enter,
   Esc, Tab/Shift+Tab and F6/Shift+F6. Close the application while a request is
   pending and confirm normal exit.

The native tests also cover timeout, response/header limits, redirects and TLS
hostname/trust validation. Arbitrary DPI changes, assistive technology and live
public services still require separate manual verification.

## Slice 5 collection acceptance checks

The same `TestHttp.ps1` commands now include persistence, variable and history
tests in a separate MFC-free `Core` library. `TestGuiHttp.ps1` additionally
drives the real Save/Open dialogs, nested item commands, Variables and History
dialogs, and unsaved-change prompts. Synthetic collection files and overridden
`LOCALAPPDATA` live only inside private temporary test directories; tests
do not touch the developer's normal history.

For manual testing, run `tests\TestGuiHttp.ps1 -SkipBuild -Manual`, then:

1. Open [tests/Fixtures/loopback.dp32.json](tests/Fixtures/loopback.dp32.json).
   Set `baseUrl` in Collection Variables to the printed HTTP address. Select
   Echo raw JSON and Send; the displayed/stored template must retain its braces
   and whitespace while the response contains the resolved `message`.
2. Create nested folders and named requests; duplicate a folder, rename it and
   move siblings. Save As to a new `.dp32.json`, close and reopen it. Confirm
   nesting, ordering, raw source, ordinary variables and TLS settings survive.
3. Save As to a second file and open the first alongside it. Edit one, close it
   and exercise Cancel, Save and Discard. The other document must stay unchanged.
4. Add a marked secret variable, reference it in a header, and Send. Save and
   inspect the JSON: the secret row has no value. Reopen and Send again; it must
   request a session value. Missing `{{names}}` must give actionable errors.
5. Leave Record History enabled on the toolbar or Collection menu, then send to fixture URLs
   with synthetic query tokens. Check that disk history contains metadata only. A
   marked secret anywhere in a collection suppresses its entire endpoint.
   Clear History and confirm the file's entries array is empty.
6. Try malformed JSON or an unsupported version in a separate test file. The
   error must leave other open documents intact. A locked destination must fail
   Save without replacing its previous complete contents.

The on-disk schema, limits, variable rules, atomic-save behavior and history
fields are documented in [docs/CollectionFormat.md](docs/CollectionFormat.md).

## Verification recorded during implementation

- The original Win32 project built successfully with x64 Debug before changes.
- After MFC was installed, the MFC scaffold built successfully as x64 Debug
  and x64 Release with MSBuild, v145 and C++20. No compilation fixes were
  needed. The Release build required execution outside the sandbox because
  MSBuild's file tracker encountered an access-denied error inside it.
- `git diff --check` and the smoke script's PowerShell syntax check passed.
- The Slice 1 smoke checks passed against both configurations. They remain
  included in the extended editor checks for MDI behavior regressions.
- Slice 2 x64 Debug and Release builds passed with MSBuild/v145/C++20, with
  no reported compiler warnings or errors. Both `-Editor` commands above
  passed all 46 assertions and exited with code 0. No external service or
  networking fixture was used. All five Slice 2 acceptance checks passed:
  editable fields, request round trips, independent documents, usable resizing
  and keyboard traversal, and unavailable Send without fabricated responses.
- The Debug window screenshot was inspected at the current display scale:
  tree, labels, URL, headers and raw body were readable and fit the maximized
  child. Arbitrary DPI/monitor changes, screen-reader behavior, reverse keyboard
  traversal and Visual Studio debugger launch have not been manually verified.
- Independent collection editing was also manually confirmed by the developer.
- Slice 3 adds the independent transport and the FastAPI/Uvicorn fixture,
  retaining the existing in-memory editor and disabled Send control.
- Slice 3 native Debug and Release integration suites passed all 29 tests in
  each configuration. The full x64 solution built successfully in both modes,
  and the Debug editor/MDI regression suite passed all 46 checks. The native
  projects compile at warning level 4 without reported warnings. Fixture
  processes and temporary certificate directories were cleaned up after both
  successful and failed test runs. `git diff --check` passed.
- All six Slice 3 acceptance checks passed: exact GET/POST transmission,
  ordinary HTTP error responses, useful refusal/timeout errors, default TLS
  validation, loopback-only tests without test-time dependency restoration,
  and a standalone MFC-free engine/test build. The public internet was used
  only for dependency setup; no live public API or SaaS was used by tests.

- Slice 4 full x64 Debug and Release solution builds passed with MSVC v145 and
  C++20, with no reported compiler warnings or errors. Both configurations
  passed all **35 native tests** and **98 GUI checks**, with exit code 0.
  GUI integration passed for
  exact GET/POST/PUT/PATCH/DELETE, JSON/raw response text, ordered headers,
  HTTP 400/500, malformed URLs/headers, refusal, TLS defaults/explicit override,
  binary and partial responses, snapshots, concurrent request selection,
  duplicate suppression, cancellation, pending document closure, splitters and
  readable response controls. Cancel's Escape accelerator also passed. Both
  response screenshots were inspected; the final splitter preserves the user's
  chosen proportions across child resizing. All six Slice 4 acceptance checks
  passed. PowerShell/Python syntax checks and `git diff --check` passed.
  Test GUI instances and temporary fixture/certificate directories were cleaned
  up. Ctrl+Enter, reverse traversal, arbitrary DPI/monitor changes, accessibility
  and Visual Studio debugger launch have not been manually exercised.

- Slice 5 full x64 Debug and Release solution builds passed with MSVC v145,
  C++20 and no reported compiler warnings/errors. Both configurations passed
  **53 native tests** and **124 GUI checks**, each with exit code 0. All six
  Slice 5 acceptance checks passed: durable ordered/nested collections,
  independent saved documents and close prompts, send-only substitution,
  actionable unresolved-variable errors, clearable metadata-only history, and
  safe rejection of malformed/unknown-version files. Secret omission and
  re-entry were checked in both native and GUI tests. The native suite also
  verifies failed atomic replacement retains the original file.
- Debug collection/response screenshots were inspected at the current display
  scale. The native Save As workflow overrides MFC's default failure cleanup,
  which would otherwise delete a destination after a failed save. Draft edits
  update only the selected tree label, avoiding repeated whole-model searches
  for every node in a large collection. Deleted subtrees cancel their jobs and
  release their response state. Test history lives in an isolated child
  `LOCALAPPDATA`; the developer's normal history is not modified.
- PowerShell/Python syntax and whitespace checks passed. Temporary fixtures,
  test instances and diagnostic files were cleaned up after verification.
  Arbitrary DPI/monitor changes, assistive technology, manual Ctrl+Enter/
  reverse navigation and Visual Studio debugger launch remain unverified.

The final Slice 5 verification commands, run from this directory, were:

```powershell
& $msbuild .\EasyPost32.slnx /p:Configuration=Debug /p:Platform=x64 /m /nologo /verbosity:minimal
& $msbuild .\EasyPost32.slnx /p:Configuration=Release /p:Platform=x64 /m /nologo /verbosity:minimal
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug -SkipBuild
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Release -SkipBuild
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Debug -SkipBuild -Screenshot .\build\slice5-debug.png
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release -SkipBuild -Screenshot .\build\slice5-release.png
git diff --check
```

Slice 6 final verification (2026-10-20):

- Full x64 Debug and Release solution builds passed with MSVC v145/C++20 and
  no reported compiler warnings/errors. Each configuration passed **74 native
  tests** (21 new interoperability tests) and **152 full GUI checks** (28 new
  interoperability checks), all with exit code 0.
- Four native production exports plus one actual GUI export per configuration
  passed the checked-in official Postman v2.1 Draft 4 schema using a validator
  registry that rejects external retrieval. Fixtures and all test traffic use
  synthetic local data. The external-reference fixture counter stayed unchanged
  during import; no imported script, external reference or upload file was run
  or fetched.
- All six Slice 6 acceptance checks passed: Postman field import; schema-valid
  supported-field round trips; warnings before lossy export; OAS 3.0/3.1 request
  selection and real Send; local references with external references reported;
  and safe rejection of bad input without damaging existing documents. Imports
  use fresh unsaved documents, and loss notes survive native save/reopen.
- Debug/Release screenshots were inspected: imported operation tree, readable
  JSON example, TLS default, response headers/body and HTTP status were visible.
  The GUI suite uses real native dialogs, including Cancel, Save As, malformed
  import and export flows. No product CLI or test hook was introduced.
- The large invalid-input case exposed quadratic array scans in JSON DOM filter
  callbacks. Streaming duplicate-key/depth/NUL validation followed by ordered
  parsing removes that scan; the original 90-second test deadline is retained.
  MSBuild tracking and the final Release GUI launch needed execution outside
  the sandbox; those retries passed without changing Windows policy settings.
- PowerShell/Python syntax checks and `git diff --check` passed. Private fixture
  directories and test GUI processes were cleaned up. Arbitrary DPI/monitor
  changes, screen readers and a live Postman application round trip were not
  exercised. The supported subset and deliberate limitations are documented in
  [docs/Interoperability.md](docs/Interoperability.md).

The final commands, from this directory with `$msbuild` set as above, were:

```powershell
& $msbuild .\EasyPost32.slnx /p:Configuration=Debug /p:Platform=x64 /m /nologo /verbosity:minimal
& $msbuild .\EasyPost32.slnx /p:Configuration=Release /p:Platform=x64 /m /nologo /verbosity:minimal
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug -SkipBuild
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Release -SkipBuild
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Debug -SkipBuild -Screenshot .\build\slice6-debug.png
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release -SkipBuild -Screenshot .\build\slice6-release.png
git diff --check
```

For a focused GUI interoperability run, add `-InteropOnly` to `TestGuiHttp.ps1`;
it passes 32 checks (including launch/exit) and validates its actual export.
The complete GUI command above always includes all earlier slice regressions.

History table refinement verification (2026-10-22):

- Full x64 Debug and Release solution builds passed without reported compiler
  warnings/errors. Both configurations passed **78 native tests** and **174 GUI
  checks**, exit code 0; the existing offline Postman schema checks also passed.
- Four new native checks cover session snapshots without on-disk credential/body
  leakage, explicit one-result resend recording, snapshot memory eviction/Clear,
  and failed atomic writes retaining the original snapshot and revision.
- Twenty-two new GUI checks cover the native six-column table, sent URL and all
  four detail tabs, exact resend bytes despite subsequent editor changes,
  duplicate suppression, newest-first insertion/selection, preserved original
  results, failed history saves retaining an inspectable new response, safe
  binary display, live refresh, cancellation and clearing/closing while pending.
- PowerShell syntax and whitespace checks passed. The captured history dialog
  was visually inspected at the current display scale. Arbitrary monitor/DPI
  changes and assistive technology remain unverified. Full history bodies are
  deliberately session-only; old metadata rows cannot reconstruct those details.

Builds used the same MSBuild solution commands above. Final test commands were:

```powershell
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug -SkipBuild
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Release -SkipBuild
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Debug -SkipBuild -Screenshot .\build\history-debug.png
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release -SkipBuild -Screenshot .\build\history-release.png
git diff --check
```

The GUI tests also capture `build/history-debug-history.png` and
`build/history-release-history.png` for the new dialog. These images contain
only synthetic loopback data and remain ignored build artifacts.

To review manually, leave Record History enabled on the toolbar or Collection menu, switch to
Request and send a request, then return to History. Click its row and inspect
the request and response detail tabs. Change collection variables and edit the
current request. Resend should use the original sent values without changing
Request. View Request should warn before replacing unsaved edits and show the
recorded response. Duplicate should create a request containing literal values
resolved with the current variables. Also try Cancel on a slow resend and Clear
History while it is pending, and confirm another collection's history stays intact.

The existing solution, project identity, icons and About dialog were retained.
The original Win32 entry point was replaced because it supplied no MFC
document/view or MDI implementation to adapt.

## JSON body editor verification (2026-11-22)

Full x64 Debug and Release solution builds passed with MSVC v145/C++20 without
reported warnings or errors. Each configuration passed **90 native tests** and
**198 GUI checks**, exit code 0, using the existing `TestHttp.ps1` and
`TestGuiHttp.ps1` commands with `-SkipBuild`. The offline official Postman schema
checks passed for the native and GUI exports.

Checks cover JSON token preservation (including duplicate keys, huge numbers,
escapes and Unicode), variables without substitution, invalid/oversized/deep
input rejection, JSON media types, header synchronisation, defaults only for new
requests, undo, coloured versus plain styles, exact formatted and unformatted
sends, read-only Raw/Pretty views, inline error diagnostics, disabled XML,
request switching, large bodies, keyboard traversal, cancellation and existing
collection/history/import workflows. PowerShell/Python syntax and
`git diff --check` passed. Debug/Release `build/json-*-pretty.png` screenshots
were inspected at the current display scale. Temporary loopback fixtures and
test application instances were cleaned up.

For a manual review, create a request, paste compact JSON and press Format JSON;
Ctrl+Z in the body restores its prior text. Switch to text/plain and confirm
colours disappear without changing the body. Use the loopback `/json-echo`
endpoint to compare response Raw/Pretty, and try malformed JSON to see the
status-bar diagnostic. Select XML to edit and inspect coloured XML without changing
its whitespace. Arbitrary DPI/monitor changes, assistive technology, reverse
keyboard traversal and manual Ctrl+Enter
remain unverified; XML validation and formatting are deferred.

## XML colouring follow-up (2026-11-22)

XML is now enabled in the selector, after JSON and plain text and before the
custom-header state. Keyboard selection, manual `text/xml` headers and `+xml`
types activate Lexilla's XML lexer. Request/response colouring is independent;
switching languages clears old token styles without changing body text.
Format JSON and response Pretty remain available only for JSON.

Full x64 Debug and Release solution builds passed without reported warnings or
errors. Both configurations passed **91 native tests** and **205 GUI checks**,
including exact XML UTF-8/whitespace echo, header preservation, request switching,
distinct XML token styles, arrow-key selection, XML/plain/JSON transitions,
read-only responses and the earlier JSON/history/import regressions. Offline
Postman schema checks passed. PowerShell/Python syntax and whitespace checks
passed; `build/xml-debug-xml.png` and `build/xml-release-xml.png` were inspected.
No dependency was added. The DPI/accessibility limitations above still apply.

Verification used the same MSBuild solution commands and, for each configuration:

```powershell
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Debug -SkipBuild
powershell.exe -NoProfile -File .\tests\TestHttp.ps1 -Configuration Release -SkipBuild
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Debug -SkipBuild -Screenshot .\build\xml-debug.png
powershell.exe -NoProfile -File .\tests\TestGuiHttp.ps1 -Configuration Release -SkipBuild -Screenshot .\build\xml-release.png
```

## Status bar feedback verification (2026-11-23)

The notice area below Verify TLS has been removed and its space reclaimed.
Request Format JSON and response Pretty errors now appear in the main status
bar. Selection prompts and formatting confirmations also use that bar; the
TLS-disabled warning appears beside the checkbox and remains on the response.

MSBuild x64 Debug and Release solution builds passed. In each configuration,
`tests\TestHttp.ps1 -Configuration <Debug|Release> -SkipBuild` passed **91 native
tests**, and `tests\TestGuiHttp.ps1 -Configuration <Debug|Release> -SkipBuild`
passed **215 GUI checks**. Offline Postman schema checks and `git diff --check`
passed. The GUI checks exercise Sending/Done, cancellation, persistent JSON
diagnostics, native menu help, request selection and MDI activation/closure.
Debug and Release `build/status-*-json-error.png` captures were inspected.

For manual review, paste invalid JSON and press Format JSON: the body must stay
unchanged and the bottom status bar must show the line/column error. Hover a
toolbar button or open a menu, then leave it: the diagnostic should return.
Send a slow loopback request to observe Sending followed by Done; inspect
transfer failures in the response pane. Uncheck Verify TLS to see its warning
beside the checkbox. Other DPI settings and screen readers were not verified.
