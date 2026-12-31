# Native tree double-clicks and dialogs; no requests are sent.
function Test-TreeRename([IntPtr]$Main) {
    $client = [MdiSmokeNative]::Client($Main)
    $other = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $otherTree = [MdiSmokeNative]::Tree($other)
    $otherRoot = [MdiSmokeNative]::Send($otherTree, 0x110A, 0, 0)
    $otherFirst = [MdiSmokeNative]::Send($otherTree, 0x110A, 4, $otherRoot.ToInt64())
    $file = Join-Path ([IO.Path]::GetTempPath()) ('easypost-rename-' + [Guid]::NewGuid().ToString('N') + '.dp32.json')
    function Wait-RenameDialog {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero) { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Expected tree rename test dialog did not appear'
    }
    function Close-RenameDialog([IntPtr]$Dialog, [int]$Button = 1) {
        [MdiSmokeNative]::PostMessage($Dialog, 0x111, [IntPtr]$Button, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($Dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if ([MdiSmokeNative]::IsWindow($Dialog)) { throw 'Tree rename test dialog did not close' }
    }
    function Request-Row([int]$Index = 0) {
        $root = [MdiSmokeNative]::Send($tree, 0x110A, 0, 0)
        $row = [MdiSmokeNative]::Send($tree, 0x110A, 4, $root.ToInt64())
        for ($i = 0; $i -lt $Index; ++$i) { $row = [MdiSmokeNative]::Send($tree, 0x110A, 1, $row.ToInt64()) }
        return $row
    }
    function Double-ClickRow([IntPtr]$Row) {
        $rect = [MdiSmokeNative]::TreeBounds($tree, $Row)
        $point = (([int](($rect.Top + $rect.Bottom) / 2)) -shl 16) -bor ($rect.Left + 4)
        [MdiSmokeNative]::PostMessage($tree, 0x203, [IntPtr]1, [IntPtr]$point) | Out-Null
    }
    function Collection-FileDialog([int]$Command) {
        [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]$Command, [IntPtr]::Zero) | Out-Null
        $dialog = Wait-RenameDialog
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $combo = [MdiSmokeNative]::Control($dialog, 1148)
            $edit = if ($combo -ne [IntPtr]::Zero) { [MdiSmokeNative]::FirstClass($combo, 'Edit') } else { [MdiSmokeNative]::Control($dialog, 1152) }
            if ($edit -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        if ($edit -eq [IntPtr]::Zero) { throw 'Collection file-name edit not found' }
        [MdiSmokeNative]::ReplaceText($edit, $file)
        Close-RenameDialog $dialog
        if ($Command -eq 0xE104) {
            $deadline = [DateTime]::UtcNow.AddSeconds(5)
            while ((-not (Test-Path -LiteralPath $file) -or [MdiSmokeNative]::Text($child).EndsWith(' *')) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        }
    }
    function Set-RequestMethod([int]$Index) {
        [MdiSmokeNative]::Send($method, 0x14E, $Index, 0) | Out-Null
        [MdiSmokeNative]::Send([MdiSmokeNative]::GetParent($method), 0x111, (0x10000 -bor 1000), $method.ToInt64()) | Out-Null
    }
    try {
        Invoke-CommandId 0xE100
        $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        [MdiSmokeNative]::ShowWindow($Main, 9) | Out-Null
        [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
        $tree = [MdiSmokeNative]::Tree($child)
        $method = [MdiSmokeNative]::Control($child, 1000)
        $body = [MdiSmokeNative]::Control($child, 1004)
        $headers = [MdiSmokeNative]::Control($child, 1003)
        $rawBody = "  untouched body`r`n"
        $rawHeaders = "X-Test: one`r`nX-Test: two"
        Set-RequestMethod 1 # POST, chosen in the Request view.
        [MdiSmokeNative]::ReplaceText($body, $rawBody)
        [MdiSmokeNative]::ReplaceText($headers, $rawHeaders)
        Collection-FileDialog 0xE104
        Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Rename fixture starts from a saved clean collection'
        [MdiSmokeNative]::Send($tree, 0x110B, 9, (Request-Row 1).ToInt64()) | Out-Null
        Double-ClickRow (Request-Row)
        $dialog = Wait-RenameDialog
        Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1200)) -ceq 'Request 1') 'Double-click targets the clicked request and edits its name without the HTTP prefix'
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($dialog, 1200), 'Cancelled rename')
        Close-RenameDialog $dialog 2
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Request-Row)) -ceq 'POST  Request 1' -and -not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Cancelling rename preserves the original name, method and clean state'
        Double-ClickRow (Request-Row)
        $dialog = Wait-RenameDialog
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($dialog, 1200), 'DELETE renamed request')
        Close-RenameDialog $dialog
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Request-Row)) -ceq 'POST  DELETE renamed request *' -and [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Renaming to a verb-like name preserves POST and marks only the name change unsaved'
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Request-Row 1)) -ceq 'GET  Request 2' -and -not [MdiSmokeNative]::Text($other).EndsWith(' *') -and [MdiSmokeNative]::TreeText($otherTree, $otherFirst) -ceq 'GET  Request 1') 'Renaming leaves the sibling request and other collection unchanged'
        Assert-Check ([MdiSmokeNative]::Send($method, 0x147, 0, 0).ToInt64() -eq 1 -and [MdiSmokeNative]::ControlText($body) -ceq $rawBody -and [MdiSmokeNative]::ControlText($headers) -ceq $rawHeaders) 'Renaming preserves the Request view method and exact body/header text'
        Invoke-CommandId 0xE103
        $saved = [IO.File]::ReadAllText($file) | ConvertFrom-Json
        Assert-Check ($saved.items[0].name -ceq 'DELETE renamed request' -and $saved.items[0].request.method -ceq 'POST' -and $saved.items[0].request.body -ceq $rawBody -and $saved.items[0].request.headersText -ceq $rawHeaders) 'Saved collections keep the request name separate from its HTTP method and raw source'
        Set-RequestMethod 2 # PUT, still changed through the Request view.
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Request-Row)) -ceq 'PUT  DELETE renamed request *') 'Changing the Request view method updates the prefix without changing the renamed request'
        Invoke-CommandId 0xE103
        $root = [MdiSmokeNative]::Send($tree, 0x110A, 0, 0)
        Double-ClickRow $root
        $deadline = [DateTime]::UtcNow.AddSeconds(3)
        while (([MdiSmokeNative]::Send($tree, 0x1127, $root.ToInt64(), 0x20).ToInt64() -band 0x20) -ne 0 -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        Assert-Check (([MdiSmokeNative]::Send($tree, 0x1127, $root.ToInt64(), 0x20).ToInt64() -band 0x20) -eq 0 -and [MdiSmokeNative]::Dialog($app.Id) -eq [IntPtr]::Zero) 'Double-clicking a container retains native expand/collapse behavior'
        Invoke-CommandId 0xE102
        Collection-FileDialog 0xE101
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
            if ([MdiSmokeNative]::Text($child) -ceq [IO.Path]::GetFileName($file)) { break }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        $tree = [MdiSmokeNative]::Tree($child)
        $method = [MdiSmokeNative]::Control($child, 1000)
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Request-Row)) -ceq 'PUT  DELETE renamed request' -and [MdiSmokeNative]::Send($method, 0x147, 0, 0).ToInt64() -eq 2) 'Reopening restores the renamed request and independently saved HTTP method'
        Invoke-CommandId 0xE102
    } finally {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}
