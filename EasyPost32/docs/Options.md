# Application Options

Open **Tools > Options** with or without a collection open. The User-Agent preset
fills the editable field below it. Editing a sample selects Custom and keeps the
edited text; choosing Custom from the dropdown clears the field. Apply saves
without closing, OK saves and closes, and Cancel discards changes since the last
successful Apply.

An empty agent produces a Yes/No warning when applied. Yes permits the empty
value, which omits the application default header. An explicit request header
named User-Agent always takes priority, including when the application default
is empty. Changes affect subsequent sends in every collection; pending requests
keep their snapshot. History Resend repeats its captured agent, including an
omitted agent, rather than substituting the current application default.

Preferences live in `%LOCALAPPDATA%\EasyPost32\options.json`, encoded as UTF-8 JSON:

```json
{
  "version": 1,
  "userAgentPreset": "custom",
  "userAgent": "MyClient/1.0"
}
```

Writes replace the file atomically. A failed save keeps the existing preferences
and running settings. A missing file uses defaults. An invalid file uses defaults
with a status-bar notice, and remains untouched until the user saves Options.
Control characters and values larger than 8192 UTF-8 bytes are rejected.

The default agent is `EasyPost32/<build version>`. MSBuild derives this version
from `git describe --tags --always`, falling back to `development` for source
archives without Git metadata. The generated header stays in the ignored build
directory. An unmodified EasyPost32 preset follows the current build on startup;
edited strings are stored as Custom and retain their exact value.

The bundled samples are examples checked in December 2026, not installed-browser
detection or a browser impersonation guarantee. No runtime network lookup occurs:

- Firefox 162: [Mozilla release notes](https://www.firefox.com/en-US/firefox/162.0.1/releasenotes/).
- Chrome 159: [Google release notes](https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-desktop_0515809033.html).
- Edge 159: [Microsoft release notes](https://learn.microsoft.com/en-us/deployedge/microsoft-edge-relnote-stable-channel).
- Safari 27.2: [Apple release notes](https://developer.apple.com/documentation/safari-release-notes/safari-27_2-release-notes).
- Browser and tool string formats: [MDN User-Agent reference](https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/Headers/User-Agent)
  and [Microsoft Edge guidance](https://learn.microsoft.com/en-us/microsoft-edge/web-platform/user-agent-guidance).
- curl uses the build's libcurl version; Python Requests uses the
  [Requests documentation version](https://requests.readthedocs.io/en/latest/_modules/requests/utils/).
- Postman uses the [Postman Runtime version](https://github.com/postmanlabs/postman-runtime/blob/develop/package.json).
- Netscape 4.71 and Internet Explorer 6.0 provide historical sample strings.

Selecting IE6 previews the committed Internet Explorer icon in the running main
window. Apply/OK keeps that appearance for the session; Cancel restores the icon
from the last successful Apply. Choosing another preset or editing the string
restores the postbox. The executable's icon is unchanged, and every launch starts
with the postbox even when the persisted user agent is IE6.
