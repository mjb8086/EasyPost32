# Helpers loaded by HttpGuiChecks; files stay in the private loopback test directory.
function Get-ResponseExportMenu([IntPtr]$Main) {
    $menu = [MdiSmokeNative]::GetMenu($Main)
    for ($i = 0; $i -lt [MdiSmokeNative]::GetMenuItemCount($menu); ++$i) {
        if ([MdiSmokeNative]::MenuText($menu, $i).Replace('&', '') -eq 'Request') {
            $request = [MdiSmokeNative]::GetSubMenu($menu, $i)
            for ($j = 0; $j -lt [MdiSmokeNative]::GetMenuItemCount($request); ++$j) {
                if ([MdiSmokeNative]::MenuText($request, $j).Replace('&', '') -eq 'Response') {
                    $response = [MdiSmokeNative]::GetSubMenu($request, $j)
                    [MdiSmokeNative]::Send($Main, 0x117, $response.ToInt64(), $j) | Out-Null # WM_INITMENUPOPUP
                    return $response
                }
            }
        }
    }
    throw 'Request > Response submenu was not found'
}

function Assert-ResponseExportsEnabled([IntPtr]$Main, [bool]$Enabled) {
    $menu = Get-ResponseExportMenu $Main
    foreach ($command in 32788..32790) {
        Assert-Check ((([MdiSmokeNative]::GetMenuState($menu, $command, 0) -band 3) -eq 0) -eq $Enabled) "Response export command $command enabled=$Enabled for the selected result"
    }
}

function Export-ResponseFile([IntPtr]$Main, [int]$Command, [string]$Path, [switch]$Cancel) {
    [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]$Command, [IntPtr]::Zero) | Out-Null
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $dialog = [MdiSmokeNative]::Dialog($app.Id)
        if ($dialog -ne [IntPtr]::Zero) {
            $combo = [MdiSmokeNative]::Control($dialog, 1148)
            $edit = if ($combo -ne [IntPtr]::Zero) { [MdiSmokeNative]::FirstClass($combo, 'Edit') } else { [MdiSmokeNative]::Control($dialog, 1152) }
            if ($edit -ne [IntPtr]::Zero) { break }
        }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $deadline)
    if ($edit -eq [IntPtr]::Zero) { throw 'Response export file-name field did not appear' }
    if (-not $Cancel) { [MdiSmokeNative]::ReplaceText($edit, $Path) }
    $button = if ($Cancel) { 2 } else { 1 }
    [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]$button, [IntPtr]::Zero) | Out-Null
    while ([MdiSmokeNative]::IsWindow($dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
    if ([MdiSmokeNative]::IsWindow($dialog)) { throw 'Response export dialog did not close' }
    if (-not $Cancel) {
        while (-not (Test-Path -LiteralPath $Path) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if (-not (Test-Path -LiteralPath $Path)) { throw 'Response export was not written' }
    }
}

function Test-ResponseTextExports([IntPtr]$Main, [IntPtr]$Child, [string]$Expected, [string]$Suffix) {
    $directory = Join-Path $env:EASYPOST_TEST_DIRECTORY 'response-exports'
    [IO.Directory]::CreateDirectory($directory) | Out-Null
    $bodyFile = Join-Path $directory ("body-caf" + [char]0xE9 + "-$Suffix.txt")
    Export-ResponseFile $Main 32788 $bodyFile
    Assert-Check ([IO.File]::ReadAllText($bodyFile, [Text.Encoding]::UTF8) -ceq $Expected) "Response body export preserves captured bytes in $Suffix mode"
    $headersFile = Join-Path $directory "headers-$Suffix.txt"
    Export-ResponseFile $Main 32789 $headersFile
    Assert-Check ([IO.File]::ReadAllText($headersFile, [Text.Encoding]::UTF8) -ceq [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($Child, 1008))) 'Response headers export preserves the final raw header block'
    $harFile = Join-Path $directory "response-$Suffix.har"
    $requestBody = [MdiSmokeNative]::Control($Child, 1004)
    $requestUrl = [MdiSmokeNative]::Control($Child, 1001)
    $oldBody = [MdiSmokeNative]::ControlText($requestBody)
    $oldUrl = [MdiSmokeNative]::ControlText($requestUrl)
    try {
        [MdiSmokeNative]::ReplaceText($requestBody, 'edited after Send')
        [MdiSmokeNative]::ReplaceText($requestUrl, 'http://127.0.0.1:1/edited-not-sent')
        Export-ResponseFile $Main 32790 $harFile
    } finally {
        [MdiSmokeNative]::ReplaceText($requestBody, $oldBody)
        [MdiSmokeNative]::ReplaceText($requestUrl, $oldUrl)
    }
    $har = [IO.File]::ReadAllText($harFile, [Text.Encoding]::UTF8) | ConvertFrom-Json
    Assert-Check ($har.log.version -ceq '1.2' -and @($har.log.entries).Count -eq 1 -and $har.log.entries[0].response.content.text -ceq $Expected) 'HAR exports exactly the selected response with original captured text'
    Assert-Check ($har.log.entries[0].request.postData.text -ceq $Expected -and $har.log.entries[0].request.url -ceq $oldUrl) 'HAR uses the sent request snapshot despite later editor changes'
    $unchanged = Join-Path $directory "cancel-$Suffix.txt"
    [IO.File]::WriteAllText($unchanged, 'keep this file')
    Export-ResponseFile $Main 32788 $unchanged -Cancel
    Assert-Check ([IO.File]::ReadAllText($unchanged) -ceq 'keep this file') 'Cancelling response export preserves existing files'
}

function Test-ResponseBinaryExport([IntPtr]$Main) {
    $directory = Join-Path $env:EASYPOST_TEST_DIRECTORY 'response-exports'
    $bodyFile = Join-Path $directory 'binary.bin'
    $harFile = Join-Path $directory 'binary.har'
    Export-ResponseFile $Main 32788 $bodyFile
    Export-ResponseFile $Main 32790 $harFile
    $har = [IO.File]::ReadAllText($harFile) | ConvertFrom-Json
    $content = $har.log.entries[0].response.content
    $bytes = [IO.File]::ReadAllBytes($bodyFile)
    Assert-Check ($bytes.Length -eq 8 -and [Convert]::ToBase64String($bytes) -ceq $content.text -and $content.encoding -ceq 'base64') 'Binary body and HAR Base64 exports agree byte-for-byte without exporting the UI placeholder'
}
