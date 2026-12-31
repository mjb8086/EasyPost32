# Loaded by SmokeMdi.ps1 with private, ephemeral loopback fixture addresses.
function Test-HttpGui([IntPtr]$Main, [string]$HttpBase, [string]$TlsBase, [string]$RefusedBase, [string]$TruncatedBase, [string]$Screenshot) {
    . (Join-Path $PSScriptRoot 'ResponseExportChecks.ps1')
    foreach ($address in @($HttpBase, $TlsBase, $RefusedBase, $TruncatedBase)) {
        $uri = [Uri]$address
        if ($uri.Host -ne '127.0.0.1' -or $uri.Scheme -notin @('http', 'https')) { throw 'GUI fixtures must use loopback HTTP(S)' }
    }
    $client = [MdiSmokeNative]::Client($Main)
    $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $method = [MdiSmokeNative]::Control($child, 1000)
    $url = [MdiSmokeNative]::Control($child, 1001)
    $send = [MdiSmokeNative]::Control($child, 1002)
    $headers = [MdiSmokeNative]::Control($child, 1003)
    $body = [MdiSmokeNative]::Control($child, 1004)
    $cancel = [MdiSmokeNative]::Control($child, 1005)
    $tls = [MdiSmokeNative]::Control($child, 1006)
    $summary = [MdiSmokeNative]::Control($child, 1007)
    $responseHeaders = [MdiSmokeNative]::Control($child, 1008)
    $responseBody = [MdiSmokeNative]::Control($child, 1009)
    $responseGoToLine = [MdiSmokeNative]::Control($child, 1234)
    $responseGoToButton = [MdiSmokeNative]::Control($child, 1235)
    $form = [MdiSmokeNative]::GetParent($method)
    $statusBar = [MdiSmokeNative]::FirstClass($Main, 'msctls_statusbar32')
    $tree = [MdiSmokeNative]::Tree($child)
    $root = [MdiSmokeNative]::Send($tree, 0x110A, 0, 0)
    $request1 = [MdiSmokeNative]::Send($tree, 0x110A, 4, $root.ToInt64())
    $request2 = [MdiSmokeNative]::Send($tree, 0x110A, 1, $request1.ToInt64())

    function Set-GuiRequest([int]$MethodIndex, [string]$Address, [string]$RawBody = '', [string]$HeaderText = '') {
        [MdiSmokeNative]::Send($method, 0x14E, $MethodIndex, 0) | Out-Null
        [MdiSmokeNative]::Send($form, 0x111, (0x10000 -bor 1000), $method.ToInt64()) | Out-Null
        [MdiSmokeNative]::ReplaceText($url, $Address)
        [MdiSmokeNative]::ReplaceText($headers, $HeaderText)
        [MdiSmokeNative]::ReplaceText($body, $RawBody)
    }
    function Start-GuiSend {
        [MdiSmokeNative]::Send($send, 0xF5, 0, 0) | Out-Null # BM_CLICK
    }
    function Wait-GuiResponse {
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        do {
            Start-Sleep -Milliseconds 25
            $text = [MdiSmokeNative]::ControlText($summary)
            if ([MdiSmokeNative]::IsWindowEnabled($send) -and $text -notmatch '^(Ready|Sending|Cancelling)') { return }
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "GUI response did not complete: $text"
    }
    function Get-GuiHex([string]$Text) {
        return [BitConverter]::ToString([Text.Encoding]::UTF8.GetBytes($Text)).Replace('-', '').ToLowerInvariant()
    }
    function Wait-GuiStatus([string]$Expected) {
        $deadline = [DateTime]::UtcNow.AddSeconds(2)
        do {
            $text = [MdiSmokeNative]::ControlText($statusBar)
            if ($text -ceq $Expected) { return }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Status bar did not show '$Expected': $text"
    }

    Assert-Check ($summary -ne [IntPtr]::Zero -and $responseHeaders -ne [IntPtr]::Zero -and $responseBody -ne [IntPtr]::Zero) 'Response summary, headers and raw body are native controls'
    Assert-Check ([MdiSmokeNative]::CueText($responseGoToLine) -ceq 'go to' -and -not [MdiSmokeNative]::IsWindowEnabled($responseGoToLine)) 'Response Go to has a placeholder and is disabled before a response'
    Assert-ResponseExportsEnabled $Main $false
    Assert-Check ([MdiSmokeNative]::Send($tls, 0xF0, 0, 0).ToInt64() -eq 1) 'TLS certificate and hostname validation are enabled by default'
    $unicode = 'caf' + [char]0xE9 + ' ' + [char]0x65E5 + [char]0x672C + ' ' + [char]::ConvertFromUtf32(0x1F680)
    $jsonBody = "{`r`n`t`"message`" : `"$unicode`",`r`n  `"numbers`" : [ 1,  2 ]`r`n}`r`n`r`n  "
    foreach ($methodIndex in 0..4) {
        $expectedMethod = @('GET', 'POST', 'PUT', 'PATCH', 'DELETE')[$methodIndex]
        $raw = if ($methodIndex -eq 0) { '' } else { $jsonBody }
        Set-GuiRequest $methodIndex "$HttpBase/inspect?literal=%2F+a&repeat=1&repeat=2" $raw "Content-Type: application/json`r`nX-Repeat: one`r`nX-Repeat: two"
        if ($methodIndex -le 1) {
            [MdiSmokeNative]::Send($form, 0x28, $url.ToInt64(), 1) | Out-Null # WM_NEXTDLGCTL
            [MdiSmokeNative]::PostMessage($url, 0x100, [IntPtr]13, [IntPtr]::Zero) | Out-Null # WM_KEYDOWN / Enter
            [MdiSmokeNative]::PostMessage($url, 0x101, [IntPtr]13, [IntPtr]::Zero) | Out-Null # WM_KEYUP
        } else { Start-GuiSend }
        Wait-GuiResponse
        $result = [MdiSmokeNative]::ControlText($responseBody) | ConvertFrom-Json
        $trigger = if ($methodIndex -le 1) { 'Enter in URL' } else { 'Send button' }
        Assert-Check ($result.method -ceq $expectedMethod -and $result.query -ceq 'literal=%2F+a&repeat=1&repeat=2' -and $result.body_hex -ceq (Get-GuiHex $raw)) "GUI $expectedMethod via $trigger sends exact method, query and raw UTF-8 body bytes"
        $repeated = @($result.headers | Where-Object { $_[0] -eq 'x-repeat' } | ForEach-Object { $_[1] })
        Assert-Check (($repeated -join ',') -ceq 'one,two' -and [MdiSmokeNative]::ControlText($responseHeaders).Contains("x-reply: one`r`nx-reply: two")) 'Repeated request and response headers remain ordered'
        Assert-Check ([MdiSmokeNative]::ControlText($summary) -match '^HTTP 200' -and [MdiSmokeNative]::ControlText($summary) -match '\d+ ms \| received \d+ bytes \| sent \d+ bytes') 'HTTP status, elapsed time and transfer sizes are displayed'
    }
    Set-GuiRequest 1 "$HttpBase/echo" $jsonBody 'Content-Type: application/json'
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $jsonBody -and [MdiSmokeNative]::ControlText($body) -ceq $jsonBody) 'Raw JSON response and request preserve whitespace, Unicode and final newlines'
    function Test-ResponseGoTo([string]$ModeName) {
        $original = [MdiSmokeNative]::ControlText($responseBody)
        $position = [MdiSmokeNative]::Send($responseBody, 2167, 2, 0).ToInt64() # SCI_POSITIONFROMLINE
        $responseForm = [MdiSmokeNative]::GetParent($responseBody)
        Assert-Check ([MdiSmokeNative]::IsWindowEnabled($responseGoToLine) -and [MdiSmokeNative]::Bounds($responseGoToLine).Right -lt [MdiSmokeNative]::Bounds($responseGoToButton).Left) 'Response Go to is enabled and its number field precedes the button'
        [MdiSmokeNative]::Send($responseForm, 0x28, $responseGoToLine.ToInt64(), 1) | Out-Null
        [MdiSmokeNative]::ReplaceText($responseGoToLine, '3')
        [MdiSmokeNative]::PostMessage($responseGoToLine, 0x100, [IntPtr]13, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 100
        Assert-Check ([MdiSmokeNative]::Send($responseBody, 2008, 0, 0).ToInt64() -eq $position -and [MdiSmokeNative]::Focus($Main) -eq $responseBody) "Response Go to Enter uses the displayed $ModeName line numbers"
        [MdiSmokeNative]::ReplaceText($responseGoToLine, '0')
        [MdiSmokeNative]::Send($responseGoToButton, 0xF5, 0, 0) | Out-Null
        Assert-Check ([MdiSmokeNative]::Send($responseBody, 2008, 0, 0).ToInt64() -eq $position -and [MdiSmokeNative]::Focus($Main) -eq $responseGoToLine) 'Invalid response line numbers preserve the body caret'
        [MdiSmokeNative]::ReplaceText($responseGoToLine, '1')
        [MdiSmokeNative]::Send($responseGoToButton, 0xF5, 0, 0) | Out-Null
        Assert-Check ([MdiSmokeNative]::Send($responseBody, 2008, 0, 0).ToInt64() -eq 0 -and [MdiSmokeNative]::ControlText($responseBody) -ceq $original -and [MdiSmokeNative]::Send($responseBody, 2140, 0, 0).ToInt64() -eq 1) 'Response Go to button navigates without modifying the read-only body'
    }
    Test-ResponseGoTo 'Raw'
    Assert-ResponseExportsEnabled $Main $true
    Test-ResponseTextExports $Main $child $jsonBody 'raw'
    Wait-GuiStatus 'Done'
    Assert-Check ($true) 'Completed request shows Done in the main status bar'
    # Read-only native edits reject user input. EM_REPLACESEL intentionally
    # remains available to an application even on an ES_READONLY control.
    [MdiSmokeNative]::Send($responseBody, 0xB1, 0, -1) | Out-Null
    [MdiSmokeNative]::Send($responseBody, 0x102, 65, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $jsonBody) 'Response body is read only'

    $contentType = [MdiSmokeNative]::Control($child, 1010)
    $formatJson = [MdiSmokeNative]::Control($child, 1011)
    $responseMode = [MdiSmokeNative]::Control($child, 1012)
    $responseForm = [MdiSmokeNative]::GetParent($responseBody)
    function Select-BodyType([int]$Index) {
        [MdiSmokeNative]::Send($contentType, 0x14E, $Index, 0) | Out-Null
        [MdiSmokeNative]::Send($form, 0x111, (0x10000 -bor 1010), $contentType.ToInt64()) | Out-Null
    }
    function Select-ResponseMode([int]$Index) {
        [MdiSmokeNative]::Send($responseMode, 0x14E, $Index, 0) | Out-Null
        [MdiSmokeNative]::Send($responseForm, 0x111, (0x10000 -bor 1012), $responseMode.ToInt64()) | Out-Null
    }
    function Save-BodyScreenshot([string]$Suffix) {
        if (-not $Screenshot) { return }
        [MdiSmokeNative]::MoveWindow($Main, 20, 20, 1200, 900, $true) | Out-Null
        [MdiSmokeNative]::ShowWindow($Main, 4) | Out-Null
        [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
        Add-Type -AssemblyName System.Drawing
        [MdiSmokeNative]::UpdateWindow($Main) | Out-Null
        $rect = [MdiSmokeNative]::Bounds($Main)
        $bitmap = New-Object System.Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        $dc = $graphics.GetHdc()
        try { if (-not [MdiSmokeNative]::PrintWindow($Main, $dc, 2)) { throw 'Body editor capture failed' } }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        $bodyScreenshot = Join-Path ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Screenshot))) ([IO.Path]::GetFileNameWithoutExtension($Screenshot) + $Suffix + '.png')
        try { $bitmap.Save($bodyScreenshot, [Drawing.Imaging.ImageFormat]::Png) }
        finally { $bitmap.Dispose() }
    }
    Assert-Check ([MdiSmokeNative]::IsScintilla($body) -and [MdiSmokeNative]::IsScintilla($responseBody)) 'Both body panes use native Scintilla controls'
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($responseMode)) 'Response mode follows response headers even when the outgoing request is JSON'
    $compact = '{"z":1e+9,"a":-0.00,"a":2,"message":"' + $unicode + '","v":[true,null]}'
    Set-GuiRequest 1 "$HttpBase/json-echo" $compact "Content-Type: application/json`r`nX-Repeat: one`r`nX-Repeat: two"
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 0 -and [MdiSmokeNative]::IsWindowEnabled($formatJson)) 'JSON headers select JSON mode and enable Format JSON'
    [MdiSmokeNative]::Send($body, 4003, 0, -1) | Out-Null # SCI_COLOURISE
    Assert-Check ([MdiSmokeNative]::Send($body, 2010, 2, 0).ToInt64() -ne [MdiSmokeNative]::Send($body, 2010, 5, 0).ToInt64()) 'JSON property and number have different lexer styles'
    [MdiSmokeNative]::Send($formatJson, 0xF5, 0, 0) | Out-Null
    $pretty = [MdiSmokeNative]::ControlText($body)
    Wait-GuiStatus 'JSON formatted. Ctrl+Z in the body undoes formatting.'
    Assert-Check ($true) 'JSON formatting confirmation uses the main status bar'
    Assert-Check ($pretty.Contains("`n  `"z`": 1e+9,") -and $pretty.Contains('"a": -0.00') -and $pretty.Contains('"a": 2') -and $pretty.Contains($unicode)) 'Request formatting preserves property order, duplicate keys, numeric tokens and Unicode'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null # SCI_UNDO
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $compact) 'A single undo restores the complete unformatted request'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request2.ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $compact) 'Undo updates the saved request draft before selection changes'
    [MdiSmokeNative]::Send($formatJson, 0xF5, 0, 0) | Out-Null
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $pretty) 'Send transmits the explicitly formatted request exactly'
    [MdiSmokeNative]::ReplaceText($body, $compact)
    Start-GuiSend
    Wait-GuiResponse
    $rawSummary = [MdiSmokeNative]::ControlText($summary)
    $rawHeaders = [MdiSmokeNative]::ControlText($responseHeaders)
    Assert-Check ([MdiSmokeNative]::IsWindowEnabled($responseMode) -and [MdiSmokeNative]::ControlText($responseBody) -ceq $compact) 'JSON suffix response enables Pretty and starts in exact Raw view'
    Select-ResponseMode 1
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $pretty -and [MdiSmokeNative]::Send($responseBody, 2140, 0, 0).ToInt64() -eq 1) 'Response Pretty view is formatted and read only'
    Test-ResponseGoTo 'Pretty'
    Test-ResponseTextExports $Main $child $compact 'pretty'
    Assert-Check ([MdiSmokeNative]::ControlText($summary) -ceq $rawSummary -and [MdiSmokeNative]::ControlText($responseHeaders) -ceq $rawHeaders -and [MdiSmokeNative]::ControlText($body) -ceq $compact) 'Pretty view retains response metadata, headers and request source'
    if ($Screenshot) {
        [MdiSmokeNative]::Send($formatJson, 0xF5, 0, 0) | Out-Null
        Save-BodyScreenshot '-pretty'
        [MdiSmokeNative]::ReplaceText($body, $compact)
    }
    Select-ResponseMode 0
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $compact) 'Returning to Raw restores the original received bytes'
    Set-GuiRequest 1 "$HttpBase/json-echo" '{"private": }' 'Content-Type: application/json'
    Start-GuiSend
    Wait-GuiResponse
    Select-ResponseMode 1
    Assert-Check ([MdiSmokeNative]::ControlText($statusBar).Contains('Pretty unavailable:') -and [MdiSmokeNative]::ControlText($statusBar).Contains('column') -and -not [MdiSmokeNative]::ControlText($summary).Contains('Pretty unavailable:')) 'Malformed JSON response reports its formatting error in the main status bar and retains response metadata'
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq '{"private": }' -and [MdiSmokeNative]::Send($responseMode, 0x147, 0, 0).ToInt64() -eq 0) 'Malformed JSON response stays unchanged in Raw view'
    $template = '{"n":{{count}},"s":"{{token}}"}'
    [MdiSmokeNative]::ReplaceText($body, $template)
    [MdiSmokeNative]::Send($formatJson, 0xF5, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body).Contains('"n": {{count}}') -and [MdiSmokeNative]::ControlText($body).Contains('"s": "{{token}}"')) 'Formatting keeps unresolved request variables without resolving secrets'
    [MdiSmokeNative]::ReplaceText($body, '{"private": }')
    [MdiSmokeNative]::Send($formatJson, 0xF5, 0, 0) | Out-Null
    $formatError = [MdiSmokeNative]::ControlText($statusBar)
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq '{"private": }' -and $formatError.Contains('column')) 'Invalid JSON remains untouched and reports its position in the main status bar'
    Start-Sleep -Milliseconds 250
    Assert-Check ([MdiSmokeNative]::ControlText($statusBar) -ceq $formatError -and -not $formatError.Contains('private')) 'JSON diagnostic survives idle updates without exposing body content'
    Save-BodyScreenshot '-json-error'
    # Native menu help temporarily takes the status pane, then restores the diagnostic.
    [MdiSmokeNative]::PostMessage($Main, 0x112, [IntPtr]0xF100, [IntPtr]0x66) | Out-Null # WM_SYSCOMMAND / SC_KEYMENU / File
    Wait-GuiStatus 'Create an empty collection'
    foreach ($step in 1..3) {
        [MdiSmokeNative]::PostMessage($Main, 0x100, [IntPtr]0x28, [IntPtr]::Zero) | Out-Null # Down through Open and Recent to Save.
        [MdiSmokeNative]::PostMessage($Main, 0x101, [IntPtr]0x28, [IntPtr]::Zero) | Out-Null
    }
    Wait-GuiStatus 'Save this collection locally'
    Assert-Check ($true) 'Native menu help still uses the status bar'
    foreach ($step in 1..2) {
        [MdiSmokeNative]::PostMessage($Main, 0x100, [IntPtr]0x1B, [IntPtr]::Zero) | Out-Null # Escape closes popup and menu bar.
        [MdiSmokeNative]::PostMessage($Main, 0x101, [IntPtr]0x1B, [IntPtr]::Zero) | Out-Null
    }
    Wait-GuiStatus $formatError
    Assert-Check ([MdiSmokeNative]::ControlText($statusBar) -ceq $formatError) 'Leaving menu help restores the JSON diagnostic'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request2.ToInt64()) | Out-Null
    Wait-GuiStatus 'Ready'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null
    Wait-GuiStatus $formatError
    Assert-Check ($true) 'Status messages follow the selected request and return with it'
    Invoke-CommandId 0xE100
    Wait-GuiStatus 'Ready'
    Invoke-CommandId 0xE102
    Wait-GuiStatus $formatError
    Assert-Check ($true) 'Changing active collections restores the correct request diagnostic'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $root.ToInt64()) | Out-Null
    Wait-GuiStatus 'Select a request in the collection tree.'
    Assert-Check ($true) 'Selection prompt uses the main status bar when a folder or collection is selected'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null
    [MdiSmokeNative]::ReplaceText($headers, "cOnTeNt-TyPe: Application/JSON; charset=utf-8`r`nX-A: one`r`nX-A: two")
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 0) 'Manual header changes synchronise the content-type selector'
    Select-BodyType 1
    Assert-Check ([MdiSmokeNative]::ControlText($headers) -ceq "Content-Type: text/plain`r`nX-A: one`r`nX-A: two" -and -not [MdiSmokeNative]::IsWindowEnabled($formatJson)) 'Plain text selection updates only Content-Type and disables JSON formatting'
    [MdiSmokeNative]::Send($body, 4003, 0, -1) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($body, 2010, 2, 0).ToInt64() -eq 0) 'Plain text mode removes JSON token styling'
    [MdiSmokeNative]::Send($contentType, 0x100, 0x28, 0) | Out-Null # Down arrow from plain text.
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 2 -and [MdiSmokeNative]::ControlText($headers) -ceq "Content-Type: application/xml`r`nX-A: one`r`nX-A: two" -and -not [MdiSmokeNative]::IsWindowEnabled($formatJson)) 'Keyboard selection reaches XML and updates only Content-Type with JSON formatting disabled'
    $xml = '<root flag="yes"><!-- note --><item>' + $unicode + '&amp;<![CDATA[raw <tag>]]></item></root>' + "`r`n  "
    [MdiSmokeNative]::ReplaceText($body, $xml)
    [MdiSmokeNative]::Send($body, 4003, 0, -1) | Out-Null
    $tagStyle = [MdiSmokeNative]::Send($body, 2010, $xml.IndexOf('root'), 0).ToInt64()
    $attributeStyle = [MdiSmokeNative]::Send($body, 2010, $xml.IndexOf('flag'), 0).ToInt64()
    $stringStyle = [MdiSmokeNative]::Send($body, 2010, ($xml.IndexOf('"yes"') + 1), 0).ToInt64()
    Assert-Check ($tagStyle -in @(1, 2) -and $attributeStyle -in @(3, 4) -and $stringStyle -eq 6) 'XML tags, attributes and quoted values have distinct lexer styles'
    [MdiSmokeNative]::ReplaceText($headers, 'Content-Type: TEXT/XML; charset=utf-8')
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 2 -and [MdiSmokeNative]::ControlText($headers) -ceq 'Content-Type: TEXT/XML; charset=utf-8' -and [MdiSmokeNative]::ControlText($body) -ceq $xml) 'Manual XML variants select XML mode without rewriting headers or body'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request2.ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $xml -and [MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 2) 'XML source and mode survive request switching'
    Set-GuiRequest 1 "$HttpBase/xml-echo" $xml 'Content-Type: application/xml'
    Start-GuiSend
    Wait-GuiResponse
    [MdiSmokeNative]::Send($responseBody, 4003, 0, -1) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $xml -and [MdiSmokeNative]::Send($responseBody, 2010, 1, 0).ToInt64() -in @(1, 2)) 'XML suffix response is colourised while request and response bytes remain exact'
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($responseMode) -and [MdiSmokeNative]::Send($responseBody, 2140, 0, 0).ToInt64() -eq 1) 'XML responses stay read only with JSON Pretty disabled'
    Save-BodyScreenshot '-xml'
    Select-BodyType 1
    [MdiSmokeNative]::Send($body, 4003, 0, -1) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($body, 2010, 1, 0).ToInt64() -eq 0 -and [MdiSmokeNative]::ControlText($body) -ceq $xml -and [MdiSmokeNative]::Send($responseBody, 2010, 1, 0).ToInt64() -in @(1, 2)) 'Switching XML to plain text clears request styles and keeps the XML response mode independent'
    [MdiSmokeNative]::ReplaceText($body, $compact)
    Select-BodyType 0
    [MdiSmokeNative]::Send($body, 4003, 0, -1) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($body, 2010, 2, 0).ToInt64() -ne [MdiSmokeNative]::Send($body, 2010, 5, 0).ToInt64() -and [MdiSmokeNative]::IsWindowEnabled($formatJson)) 'Switching XML/plain text back to JSON restores JSON highlighting and formatting'
    [MdiSmokeNative]::ReplaceText($headers, 'Content-Type: application/octet-stream')
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 3) 'Unrecognised media types retain custom mode'
    [MdiSmokeNative]::ReplaceText($headers, '')
    Assert-Check ([MdiSmokeNative]::Send($contentType, 0x147, 0, 0).ToInt64() -eq 3 -and [MdiSmokeNative]::ControlText($headers) -ceq '') 'Existing requests can retain an absent Content-Type'

    foreach ($code in @(400, 500)) {
        Set-GuiRequest 0 "$HttpBase/status/$code"
        Start-GuiSend
        Wait-GuiResponse
        Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith("HTTP $code ") -and [MdiSmokeNative]::ControlText($responseBody) -ceq "fixture status $code") "HTTP $code is displayed as an HTTP response with its body"
    }
    Set-GuiRequest 0 "$RefusedBase/ready"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Transport error (connection)') -and [MdiSmokeNative]::ControlText($responseBody) -eq '') 'Connection failure is distinct from an HTTP error and clears stale body content'
    Assert-ResponseExportsEnabled $Main $false
    Set-GuiRequest 0 'not-a-url'
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Transport error (invalid request)')) 'Malformed URL is reported without crashing'
    Set-GuiRequest 0 "$HttpBase/ready" '' 'Unfinished synthetic header'
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Request not sent: Header line 1')) 'Incomplete headers fail before sending with an actionable diagnostic'
    Set-GuiRequest 0 "$HttpBase/binary"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody).StartsWith('[Binary or non-UTF-8 response: 8 captured bytes.')) 'Binary bytes are replaced by a safe text placeholder'
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($responseGoToLine) -and -not [MdiSmokeNative]::IsWindowEnabled($responseGoToButton)) 'Response Go to is disabled for the binary placeholder'
    Test-ResponseBinaryExport $Main
    Set-GuiRequest 0 "$TruncatedBase/"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).Contains('captured content may be incomplete') -and [MdiSmokeNative]::ControlText($summary).Contains('HTTP 200') -and [MdiSmokeNative]::ControlText($responseBody) -ceq 'short') 'Interrupted responses display partial data with an explicit transport error'

    Set-GuiRequest 0 "$TlsBase/ready"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Transport error (TLS)')) 'Untrusted TLS certificate fails under the default GUI setting'
    [MdiSmokeNative]::Send($tls, 0xF5, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($tls, 0xF0, 0, 0).ToInt64() -eq 0) 'The unchecked TLS checkbox reflects the explicit verification override'
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('HTTP 200') -and [MdiSmokeNative]::ControlText($summary).Contains('TLS verification was DISABLED') -and [MdiSmokeNative]::ControlText($responseBody) -ceq 'ready') 'Explicit TLS override is honored and recorded visibly on its response'
    [MdiSmokeNative]::Send($tls, 0xF5, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($summary).Contains('TLS verification was DISABLED')) 'Re-enabling TLS does not hide the previous response warning'

    Set-GuiRequest 1 "$HttpBase/slow-inspect" $jsonBody
    Start-GuiSend
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($send) -and [MdiSmokeNative]::IsWindowEnabled($cancel) -and [MdiSmokeNative]::ControlText($summary).StartsWith('Sending')) 'Pending request has a visible progress state and disables duplicate Send'
    Assert-ResponseExportsEnabled $Main $false
    Wait-GuiStatus 'Sending...'
    Assert-Check ($true) 'Pending request shows Sending in the main status bar'
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($tls)) 'In-flight TLS setting stays visible and cannot be changed for the active transfer'
    [MdiSmokeNative]::Send($form, 0x111, 1002, $send.ToInt64()) | Out-Null
    Invoke-CommandId 32771 # Also attempt a duplicate through the menu command.
    $watch = [Diagnostics.Stopwatch]::StartNew()
    [MdiSmokeNative]::ReplaceText($body, 'edited while sending')
    Invoke-CommandId 0xE100
    Invoke-CommandId 0xE102
    $watch.Stop()
    Assert-Check ($watch.ElapsedMilliseconds -lt 1500 -and [MdiSmokeNative]::ControlText($body) -ceq 'edited while sending') 'Editing and opening/closing another collection stay responsive during a slow request'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request2.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Ready') -and [MdiSmokeNative]::ControlText($responseBody) -eq '') 'Switching requests does not show the other request response'
    Assert-ResponseExportsEnabled $Main $false
    Set-GuiRequest 0 "$HttpBase/ready"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq 'ready') 'Another request in the same collection can complete independently'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null
    Wait-GuiResponse
    $result = [MdiSmokeNative]::ControlText($responseBody) | ConvertFrom-Json
    Assert-Check ($result.body_hex -ceq (Get-GuiHex $jsonBody) -and [MdiSmokeNative]::ControlText($body) -ceq 'edited while sending') 'In-flight worker uses a snapshot and returns to the correct request after selection changes'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request2.ToInt64()) | Out-Null
    Set-GuiRequest 0 "$HttpBase/send-count"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq '1') 'Fixture observed exactly one request despite repeated pending Send commands'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $request1.ToInt64()) | Out-Null

    Set-GuiRequest 0 "$HttpBase/delay/3000"
    Start-GuiSend
    [MdiSmokeNative]::Send($cancel, 0xF5, 0, 0) | Out-Null
    Wait-GuiResponse
    Wait-GuiStatus 'Done'
    Assert-Check ($true) 'Cancelled transfer finishes with Done while response metadata explains cancellation'
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Transport error (cancelled)') -and -not [MdiSmokeNative]::IsWindowEnabled($cancel)) 'Cancel interrupts a pending transfer and returns the editor to a usable state'
    Start-GuiSend
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Sending')) 'A cancelled request can be sent again before testing Escape'
    [MdiSmokeNative]::PostMessage($body, 0x100, [IntPtr]0x1B, [IntPtr]::Zero) | Out-Null
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Transport error (cancelled)')) 'Escape cancels through the application keyboard accelerator'
    for ($i = 0; $i -lt 3; ++$i) {
        Invoke-CommandId 0xE100
        $closing = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($closing, 1001), "$HttpBase/delay/3000")
        Invoke-CommandId 32771
        $watch.Restart()
        Invoke-CommandId 0xE102
        $watch.Stop()
        Assert-Check (-not [MdiSmokeNative]::IsWindow($closing) -and $watch.ElapsedMilliseconds -lt 1000) 'Closing a pending collection releases its window promptly and safely'
    }
    Start-Sleep -Milliseconds 2200
    [MdiSmokeNative]::Send($client, 0x222, $child.ToInt64(), 0) | Out-Null
    Set-GuiRequest 0 "$HttpBase/status/200"
    Start-GuiSend
    Wait-GuiResponse
    Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq 'fixture status 200') 'Late completion after document closure cannot corrupt a surviving collection'

    [MdiSmokeNative]::MoveWindow($Main, 20, 20, 1200, 900, $true) | Out-Null
    [MdiSmokeNative]::ShowWindow($Main, 4) | Out-Null
    [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
    $rightSplitter = [MdiSmokeNative]::GetParent($form)
    $before = [MdiSmokeNative]::Bounds($form)
    $splitBounds = [MdiSmokeNative]::Bounds($rightSplitter)
    $point = (($before.Bottom - $splitBounds.Top + 2) -shl 16) -bor 80
    # Enlarge the response before checking visible controls; smaller panes
    # intentionally scroll their minimum-size content.
    $moved = (($before.Bottom - $splitBounds.Top - 78) -shl 16) -bor 80
    [MdiSmokeNative]::PostMessage($rightSplitter, 0x201, [IntPtr]1, [IntPtr]$point) | Out-Null
    [MdiSmokeNative]::PostMessage($rightSplitter, 0x200, [IntPtr]1, [IntPtr]$moved) | Out-Null
    [MdiSmokeNative]::PostMessage($rightSplitter, 0x202, [IntPtr]::Zero, [IntPtr]$moved) | Out-Null
    Start-Sleep -Milliseconds 200
    $after = [MdiSmokeNative]::Bounds($form)
    Assert-Check ($after.Bottom -lt $before.Bottom) 'Dragging the request/response splitter resizes the native panes'
    # Exercise Send through the active collection's Request menu command.
    Set-GuiRequest 0 "$HttpBase/inspect"
    Invoke-CommandId 32771
    Wait-GuiResponse
    foreach ($control in @($summary, $responseHeaders, $responseBody)) {
        $bounds = [MdiSmokeNative]::Bounds($control)
        $parentBounds = [MdiSmokeNative]::Bounds([MdiSmokeNative]::GetParent($control))
        Assert-Check ($bounds.Bottom -le $parentBounds.Bottom -and $bounds.Right -le $parentBounds.Right -and ($bounds.Bottom - $bounds.Top) -gt 30) "Response control $([MdiSmokeNative]::GetDlgCtrlID($control)) fits the visible pane: height=$($bounds.Bottom - $bounds.Top), bottom=$($bounds.Bottom)/$($parentBounds.Bottom), right=$($bounds.Right)/$($parentBounds.Right)"
    }
    if ($Screenshot) {
        Add-Type -AssemblyName System.Drawing
        [MdiSmokeNative]::UpdateWindow($Main) | Out-Null
        $rect = [MdiSmokeNative]::Bounds($Main)
        $bitmap = New-Object System.Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        $dc = $graphics.GetHdc()
        try { if (-not [MdiSmokeNative]::PrintWindow($Main, $dc, 2)) { throw 'Window capture failed' } }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        try { $bitmap.Save([IO.Path]::GetFullPath($Screenshot), [Drawing.Imaging.ImageFormat]::Png) }
        finally { $bitmap.Dispose() }
    }
    # Leave a request pending so SmokeMdi also verifies application-wide shutdown.
    Set-GuiRequest 0 "$HttpBase/delay/3000"
    Start-GuiSend
}
