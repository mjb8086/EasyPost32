function Test-CollectionHistory([IntPtr]$Main, [string]$HttpBase, [string]$WorkDirectory, [string]$Screenshot) {
    . (Join-Path $PSScriptRoot 'HistoryChecks.ps1')
    $client = [MdiSmokeNative]::Client($Main)
    $id = [Guid]::NewGuid().ToString()
    $fixturePath = Join-Path $WorkDirectory 'collection-history.dp32.json'
    $fixture = [ordered]@{
        format='EasyPost32.collection'; version=1; id=$id; name='History fixture';
        variables=@(@{name='baseUrl';value="$HttpBase/inspect?marker=old";secret=$false}, @{name='message';value='old body';secret=$false}, @{name='token';value='old-token';secret=$false})
        items=@(@{type='request';id='request-a';name='Original';request=@{method='POST';url='{{baseUrl}}';headersText="Authorization: Bearer {{token}}`r`nContent-Type: application/json";body='{"message":"{{message}}"}';verifyTls=$true}})
    }
    [IO.File]::WriteAllText($fixturePath, ($fixture | ConvertTo-Json -Depth 12))
    function Wait-HistoryDialog {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero) { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Expected collection history dialog did not appear'
    }
    function Finish-HistoryDialog([IntPtr]$Dialog, [int]$Button) {
        $message = if ([MdiSmokeNative]::FirstClass($Dialog, 'DirectUIHWND') -ne [IntPtr]::Zero) { 0x466 } else { 0x111 }
        [MdiSmokeNative]::PostMessage($Dialog, $message, [IntPtr]$Button, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($Dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if ([MdiSmokeNative]::IsWindow($Dialog)) { throw 'Collection history dialog did not close' }
    }
    function Wait-HistoryRows([int]$Count) {
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        while (([MdiSmokeNative]::Send($table, 0x1004, 0, 0).ToInt64() -ne $Count -or -not [MdiSmokeNative]::IsWindowEnabled($resend)) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        Assert-Check ([MdiSmokeNative]::Send($table, 0x1004, 0, 0).ToInt64() -eq $Count -and [MdiSmokeNative]::IsWindowEnabled($resend)) "Collection history contains $Count completed results"
    }
    function Wait-HistoryResponse {
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        do {
            if ([MdiSmokeNative]::ControlText($summary).StartsWith('HTTP 200') -and [MdiSmokeNative]::IsWindowEnabled($send)) { return }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw ('Collection request did not complete: ' + [MdiSmokeNative]::ControlText($summary))
    }
    [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE101, [IntPtr]::Zero) | Out-Null
    $dialog = Wait-HistoryDialog
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $combo = [MdiSmokeNative]::Control($dialog, 1148)
        $fileEdit = if ($combo -ne [IntPtr]::Zero) { [MdiSmokeNative]::FirstClass($combo, 'Edit') } else { [MdiSmokeNative]::Control($dialog, 1152) }
        if ($fileEdit -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $deadline)
    [MdiSmokeNative]::ReplaceText($fileEdit, $fixturePath)
    Finish-HistoryDialog $dialog 1
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    while (@([MdiSmokeNative]::Children($client)).Count -ne 2 -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
    $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    [MdiSmokeNative]::ShowWindow($Main, 9) | Out-Null
    [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
    $tabs = [MdiSmokeNative]::Control($child, 1013)
    $tree = [MdiSmokeNative]::Tree($child)
    $url = [MdiSmokeNative]::Control($child, 1001)
    $headers = [MdiSmokeNative]::Control($child, 1003)
    $body = [MdiSmokeNative]::Control($child, 1004)
    $summary = [MdiSmokeNative]::Control($child, 1007)
    $responseBody = [MdiSmokeNative]::Control($child, 1009)
    $send = [MdiSmokeNative]::Control($child, 1002)
    Assert-Check ([MdiSmokeNative]::ControlText($url) -ceq '{{baseUrl}}') 'Synthetic history collection loads its authored request template'
    Assert-Check ($tabs -ne [IntPtr]::Zero -and [MdiSmokeNative]::Send($tabs, 0x1304, 0, 0).ToInt64() -eq 2 -and [MdiSmokeNative]::IsWindowVisible($body)) 'Collection opens with native Request and History tabs above the editor'
    $historyPath = Get-CollectionHistoryPath $id
    Assert-Check (-not (Test-Path -LiteralPath $historyPath)) 'Opening a collection does not create or load a global history file'
    Assert-Check (Get-HistoryRecording) 'Global history recording starts enabled'
    [MdiSmokeNative]::Send($send, 0xF5, 0, 0) | Out-Null
    Wait-HistoryResponse
    Assert-Check (([IO.File]::ReadAllText($historyPath) | ConvertFrom-Json).entries.Count -eq 1) 'The first send records history without opening History or enabling recording'
    $history = Open-CollectionHistory $child
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($history, 1210), 0xF5, 0, 0) | Out-Null
    Set-HistoryRecording $false
    [MdiSmokeNative]::Send($tabs, 0x100, 0x27, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 0) 'Disabled History tab rejects keyboard navigation'
    Invoke-CommandId 32783
    Assert-Check ([MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 0) 'Collection History command cannot open the disabled tab'
    Set-HistoryRecording $true
    $history = Open-CollectionHistory $child
    $table = [MdiSmokeNative]::Control($history, 1212)
    $resend = [MdiSmokeNative]::Control($history, 1217)
    Assert-Check ([MdiSmokeNative]::IsWindowVisible($table) -and -not [MdiSmokeNative]::IsWindowVisible($body) -and [MdiSmokeNative]::ControlText($url) -ceq '{{baseUrl}}') 'History replaces the right-hand page and preserves the request editor'
    Assert-Check ([MdiSmokeNative]::Control($history, 1209) -eq [IntPtr]::Zero) 'History page no longer has a per-collection recording checkbox'
    [MdiSmokeNative]::SelectCollectionTab($child, 0)
    [MdiSmokeNative]::Send($send, 0xF5, 0, 0) | Out-Null
    Wait-HistoryResponse
    $capturedResponse = [MdiSmokeNative]::ControlText($responseBody)
    Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Recording a response does not dirty the collection'
    $history = Open-CollectionHistory $child
    Wait-HistoryRows 1
    Assert-Check (@(([IO.File]::ReadAllText($historyPath) | ConvertFrom-Json).entries[0].PSObject.Properties).Count -eq 6) 'Collection history persists only its six sanitized metadata fields'
    [MdiSmokeNative]::SelectCollectionTab($child, 0)
    [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]32782, [IntPtr]::Zero) | Out-Null
    $variables = Wait-HistoryDialog
    foreach ($change in @(@(0,"$HttpBase/inspect?marker=new"), @(1,'new body'), @(2,'new-token'))) {
        [MdiSmokeNative]::Send([MdiSmokeNative]::Control($variables, 1201), 0x186, $change[0], 0) | Out-Null
        [MdiSmokeNative]::Send($variables, 0x111, (0x10000 -bor 1201), [MdiSmokeNative]::Control($variables, 1201).ToInt64()) | Out-Null
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($variables, 1203), $change[1])
        [MdiSmokeNative]::Send([MdiSmokeNative]::Control($variables, 1205), 0xF5, 0, 0) | Out-Null
    }
    Finish-HistoryDialog $variables 1
    [MdiSmokeNative]::ReplaceText($url, "$HttpBase/status/500")
    [MdiSmokeNative]::ReplaceText($body, 'unsaved editor text')
    $history = Open-CollectionHistory $child
    [MdiSmokeNative]::Send($resend, 0xF5, 0, 0) | Out-Null
    Wait-HistoryRows 2
    [MdiSmokeNative]::SelectHistoryTab($history, 3)
    $wire = [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($history, 1214)) | ConvertFrom-Json
    Assert-Check ($wire.query -ceq 'marker=old' -and @($wire.headers | Where-Object { $_[0] -ceq 'authorization' -and $_[1] -ceq 'Bearer old-token' }).Count -eq 1 -and $wire.body_hex -ceq ([BitConverter]::ToString([Text.Encoding]::UTF8.GetBytes('{"message":"old body"}')).Replace('-','').ToLowerInvariant())) 'Resend repeats the previously captured URL, headers and body despite changed variables'
    Assert-Check ([MdiSmokeNative]::ControlText($url).EndsWith('/status/500') -and [MdiSmokeNative]::ControlText($body) -ceq 'unsaved editor text' -and [MdiSmokeNative]::ControlText($responseBody) -ceq $capturedResponse) 'Resend leaves the Request editor and its response untouched'
    [MdiSmokeNative]::PostMessage([MdiSmokeNative]::Control($history, 1222), 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    $warning = Wait-HistoryDialog
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    $warningElement = [Windows.Automation.AutomationElement]::FromHandle($warning)
    $warningText = ($warningElement.FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name }) -join ' '
    Assert-Check ($warningText.Contains('Unsaved changes') -and $warningText.Contains('Replace request') -and $warningText.Contains('Cancel')) 'View Request presents an explicit overwrite warning with Replace and Cancel'
    Finish-HistoryDialog $warning 2
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'unsaved editor text' -and [MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 1) 'Cancelling View Request retains edits and the History tab'
    [MdiSmokeNative]::PostMessage([MdiSmokeNative]::Control($history, 1222), 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    $warning = Wait-HistoryDialog
    Finish-HistoryDialog $warning 6
    Assert-Check ([MdiSmokeNative]::ControlText($url) -ceq '{{baseUrl}}' -and [MdiSmokeNative]::ControlText($body) -ceq '{"message":"{{message}}"}' -and [MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 0) 'View Request restores the original authored template and switches to Request'
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Recorded response (') -and [MdiSmokeNative]::ControlText($summary).Contains('HTTP 200') -and ([MdiSmokeNative]::ControlText($responseBody) | ConvertFrom-Json).query -ceq 'marker=old') 'Request displays the actual historical response with its recorded timestamp'
    $history = Open-CollectionHistory $child
    $countBefore = [MdiSmokeNative]::Send($tree, 0x1105, 0, 0).ToInt64()
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($history, 1223), 0xF5, 0, 0) | Out-Null
    $copy = [MdiSmokeNative]::Send($tree, 0x110A, 9, 0)
    Assert-Check ([MdiSmokeNative]::Send($tree, 0x1105, 0, 0).ToInt64() -eq $countBefore + 1 -and [MdiSmokeNative]::TreeText($tree, $copy).EndsWith(' copy *')) 'Duplicate adds and selects an unsaved request in the collection tree'
    Assert-Check ([MdiSmokeNative]::ControlText($url) -ceq "$HttpBase/inspect?marker=new" -and [MdiSmokeNative]::ControlText($body) -ceq '{"message":"new body"}' -and [MdiSmokeNative]::ControlText($headers).Contains('Bearer new-token')) 'Duplicate stores literal URL, body and header values resolved from current collection variables'
    Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Ready.') -and [MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 0) 'Duplicate opens Request without pretending it has already sent a response'
    $history = Open-CollectionHistory $child
    Invoke-CommandId 0xE100
    $other = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $otherHistory = Open-CollectionHistory $other
    Assert-Check ([MdiSmokeNative]::Send([MdiSmokeNative]::Control($otherHistory, 1212), 0x1004, 0, 0).ToInt64() -eq 0 -and (Get-HistoryRecording)) 'A new collection shares global recording and has independent history entries'
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($otherHistory, 1210), 0xF5, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($table, 0x1004, 0, 0).ToInt64() -eq 2) 'Clearing another collection does not affect this history'
    # Exercise the toolbar click route rather than only WM_COMMAND.
    Set-HistoryRecording $false -Toolbar
    foreach ($window in @($child, $other)) {
        $windowTabs = [MdiSmokeNative]::Control($window, 1013)
        Assert-Check ([MdiSmokeNative]::Send($windowTabs, 0x130B, 0, 0).ToInt64() -eq 0 -and [MdiSmokeNative]::IsWindowVisible([MdiSmokeNative]::Control($window, 1004))) 'Disabling recording returns each open History page to Request'
        [MdiSmokeNative]::Send($windowTabs, 0x100, 0x27, 0) | Out-Null
        Assert-Check ([MdiSmokeNative]::Send($windowTabs, 0x130B, 0, 0).ToInt64() -eq 0) 'History stays disabled in each open collection'
    }
    Invoke-CommandId 0xE100
    $disabledChild = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $disabledTabs = [MdiSmokeNative]::Control($disabledChild, 1013)
    [MdiSmokeNative]::Send($disabledTabs, 0x100, 0x27, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($disabledTabs, 0x130B, 0, 0).ToInt64() -eq 0) 'A collection created with recording off inherits the disabled tab'
    Invoke-CommandId 0xE102
    Set-HistoryRecording $true
    $otherHistory = Open-CollectionHistory $other
    [MdiSmokeNative]::Send($client, 0x222, $child.ToInt64(), 0) | Out-Null
    $history = Open-CollectionHistory $child
    Assert-Check ([MdiSmokeNative]::Send($table, 0x1004, 0, 0).ToInt64() -eq 2) 'Re-enabling history retains the existing collection entries'
    [MdiSmokeNative]::SelectCollectionTab($child, 0)
    [MdiSmokeNative]::ReplaceText($url, "$HttpBase/delay/800")
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($child, 1000), 0x14E, 0, 0) | Out-Null
    [MdiSmokeNative]::Send([MdiSmokeNative]::GetParent($url), 0x111, (0x10000 -bor 1000), [MdiSmokeNative]::Control($child, 1000).ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($send, 0xF5, 0, 0) | Out-Null
    Set-HistoryRecording $false
    Set-HistoryRecording $true
    Wait-HistoryResponse
    $history = Open-CollectionHistory $child
    Assert-Check ([MdiSmokeNative]::Send($table, 0x1004, 0, 0).ToInt64() -eq 2) 'Disabling recording during a send prevents capture even after re-enabling'
    # Restore the duplicate's authored content before the existing save/reopen checks.
    [MdiSmokeNative]::SelectCollectionTab($child, 0)
    [MdiSmokeNative]::ReplaceText($url, "$HttpBase/inspect?marker=new")
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($child, 1000), 0x14E, 1, 0) | Out-Null
    [MdiSmokeNative]::Send([MdiSmokeNative]::GetParent($url), 0x111, (0x10000 -bor 1000), [MdiSmokeNative]::Control($child, 1000).ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($client, 0x222, $other.ToInt64(), 0) | Out-Null
    Invoke-CommandId 0xE102
    if ($Screenshot) {
        Add-Type -AssemblyName System.Drawing
        [MdiSmokeNative]::ShowWindow($Main, 9) | Out-Null
        [MdiSmokeNative]::MoveWindow($Main, 20, 20, 1200, 900, $true) | Out-Null
        [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
        [MdiSmokeNative]::UpdateWindow($Main) | Out-Null
        $rect = [MdiSmokeNative]::Bounds($Main)
        $bitmap = New-Object Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap); $dc = $graphics.GetHdc()
        try { if (-not [MdiSmokeNative]::PrintWindow($Main, $dc, 2)) { throw 'History tab capture failed' } }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        $tabScreenshot = Join-Path ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Screenshot))) ([IO.Path]::GetFileNameWithoutExtension($Screenshot) + '-tabs.png')
        try { $bitmap.Save($tabScreenshot, [Drawing.Imaging.ImageFormat]::Png) }
        finally { $bitmap.Dispose() }
    }
    Invoke-CommandId 0xE103
    $saved = [IO.File]::ReadAllText($fixturePath) | ConvertFrom-Json
    Assert-Check ($saved.items[1].request.url -ceq "$HttpBase/inspect?marker=new" -and $saved.items[1].request.body -ceq '{"message":"new body"}') 'Saving persists the duplicated literal request content'
    Invoke-CommandId 0xE102
    [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE101, [IntPtr]::Zero) | Out-Null
    $dialog = Wait-HistoryDialog
    $combo = [MdiSmokeNative]::Control($dialog, 1148)
    $fileEdit = [MdiSmokeNative]::FirstClass($combo, 'Edit')
    [MdiSmokeNative]::ReplaceText($fileEdit, $fixturePath)
    Finish-HistoryDialog $dialog 1
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        if ([MdiSmokeNative]::Text($child) -ceq 'collection-history.dp32.json') { break }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $deadline)
    Assert-Check ([MdiSmokeNative]::Text($child) -ceq 'collection-history.dp32.json') 'Reopened collection is active after its file dialog closes'
    $history = Open-CollectionHistory $child
    Assert-Check ([MdiSmokeNative]::Send([MdiSmokeNative]::Control($history, 1212), 0x1004, 0, 0).ToInt64() -eq 2 -and -not [MdiSmokeNative]::IsWindowEnabled([MdiSmokeNative]::Control($history, 1217)) -and -not [MdiSmokeNative]::IsWindowEnabled([MdiSmokeNative]::Control($history, 1222)) -and -not [MdiSmokeNative]::IsWindowEnabled([MdiSmokeNative]::Control($history, 1223))) 'Reopened metadata-only rows cannot resend, view or duplicate missing details'
    Assert-Check (-not (Test-Path -LiteralPath (Join-Path $env:LOCALAPPDATA 'EasyPost32\history.json'))) 'Collection workflow never creates a global history file'
    Invoke-CommandId 0xE102
    Invoke-CommandId 0xE102
    $emptyMenu = [MdiSmokeNative]::GetMenu($Main)
    $menuLabels = @(for ($index = 0; $index -lt [MdiSmokeNative]::GetMenuItemCount($emptyMenu); ++$index) {
        [MdiSmokeNative]::MenuText($emptyMenu, $index).Replace('&', '')
    })
    Assert-Check ($menuLabels -contains 'Collection' -and $menuLabels -notcontains 'History') 'The main menu is named Collection with no documents open'
    Invoke-CommandId 0xE100
    Set-HistoryRecording $false
}
