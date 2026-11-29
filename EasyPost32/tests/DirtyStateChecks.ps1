# Runs in a separate synthetic document; the editor smoke documents are retained.
function Test-DirtyState([IntPtr]$Main) {
    $client = [MdiSmokeNative]::Client($Main)
    $file = Join-Path ([IO.Path]::GetTempPath()) ("easypost-dirty-" + [Guid]::NewGuid().ToString('N') + '.dp32.json')
    function Wait-DirtyDialog {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero) { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Expected dirty-state test dialog did not appear'
    }
    try {
        Invoke-CommandId 0xE100
        $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        $tree = [MdiSmokeNative]::Tree($child)
        $root = [MdiSmokeNative]::Send($tree, 0x110A, 0, 0)
        $first = [MdiSmokeNative]::Send($tree, 0x110A, 4, $root.ToInt64())
        $second = [MdiSmokeNative]::Send($tree, 0x110A, 1, $first.ToInt64())
        $body = [MdiSmokeNative]::Control($child, 1004)
        Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'An untouched new collection starts clean'
        [MdiSmokeNative]::ReplaceText($body, 'edited body')
        Assert-Check ([MdiSmokeNative]::Text($child).EndsWith(' *') -and [MdiSmokeNative]::TreeText($tree, $first).EndsWith(' *') -and -not [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) "An edit marks its collection and only the changed request: title=$([MdiSmokeNative]::Text($child)), first=$([MdiSmokeNative]::TreeText($tree, $first)), second=$([MdiSmokeNative]::TreeText($tree, $second))"
        [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null
        Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *') -and -not [MdiSmokeNative]::TreeText($tree, $first).EndsWith(' *')) 'Undo to the initial baseline clears both markers'
        [MdiSmokeNative]::ReplaceText($body, 'saved body')
        [MdiSmokeNative]::Send($tree, 0x110B, 9, $second.ToInt64()) | Out-Null
        [MdiSmokeNative]::ReplaceText($body, 'second saved body')
        Assert-Check ([MdiSmokeNative]::TreeText($tree, $first).EndsWith(' *') -and [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) 'Switching requests retains each dirty indicator'
        [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE104, [IntPtr]::Zero) | Out-Null
        $dialog = Wait-DirtyDialog
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $combo = [MdiSmokeNative]::Control($dialog, 1148)
            $edit = if ($combo -ne [IntPtr]::Zero) { [MdiSmokeNative]::FirstClass($combo, 'Edit') } else { [MdiSmokeNative]::Control($dialog, 1152) }
            if ($edit -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        if ($edit -eq [IntPtr]::Zero) { throw 'Save As file name field was not found' }
        [MdiSmokeNative]::ReplaceText($edit, $file)
        [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]1, [MdiSmokeNative]::Control($dialog, 1)) | Out-Null
        while (([MdiSmokeNative]::IsWindow($dialog) -or -not (Test-Path -LiteralPath $file) -or [MdiSmokeNative]::Text($child).EndsWith(' *')) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        Assert-Check ((Test-Path -LiteralPath $file) -and -not [MdiSmokeNative]::Text($child).EndsWith(' *') -and -not [MdiSmokeNative]::TreeText($tree, $first).EndsWith(' *') -and -not [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) "Successful Save As clears markers: file=$(Test-Path -LiteralPath $file), title=$([MdiSmokeNative]::Text($child)), first=$([MdiSmokeNative]::TreeText($tree, $first)), second=$([MdiSmokeNative]::TreeText($tree, $second))"
        $saved = [IO.File]::ReadAllText($file) | ConvertFrom-Json
        Assert-Check ($saved.items[0].name -ceq 'Request 1' -and $saved.items[1].name -ceq 'Request 2') 'Asterisks are never written into saved request names'
        [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null
        Assert-Check ([MdiSmokeNative]::Text($child).EndsWith(' *') -and [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) 'Save retains editor undo and undo is compared with the new saved baseline'
        [MdiSmokeNative]::Send($body, 2011, 0, 0) | Out-Null
        Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *') -and -not [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) 'Redo to saved content clears dirty indicators'
        [MdiSmokeNative]::ReplaceText($body, 'save must fail')
        $lock = [IO.File]::Open($file, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
        try {
            [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE103, [IntPtr]::Zero) | Out-Null
            $dialog = Wait-DirtyDialog
            Assert-Check ([MdiSmokeNative]::StaticText($dialog).Contains('previous contents were retained') -and [MdiSmokeNative]::Text($child).EndsWith(' *') -and [MdiSmokeNative]::TreeText($tree, $second).EndsWith(' *')) 'Failed save keeps both dirty markers and the previous saved baseline'
            [MdiSmokeNative]::PostMessage($dialog, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null # Close the informational save-error message.
            $deadline = [DateTime]::UtcNow.AddSeconds(5)
            while ([MdiSmokeNative]::IsWindow($dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
            Assert-Check (-not [MdiSmokeNative]::IsWindow($dialog)) 'The expected save-error message is dismissed before further checks'
        } finally { $lock.Dispose() }
        [MdiSmokeNative]::ReplaceText($body, 'second saved body')
        Assert-Check (-not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Manually restoring saved content after a failed save clears dirty state'
        Invoke-CommandId 32778
        $copy = [MdiSmokeNative]::Send($tree, 0x110A, 9, 0)
        Assert-Check ([MdiSmokeNative]::TreeText($tree, $copy).EndsWith(' copy *') -and [MdiSmokeNative]::Text($child).EndsWith(' *')) 'A duplicated request is marked unsaved immediately'
        Invoke-CommandId 0xE103
        Assert-Check (-not [MdiSmokeNative]::TreeText($tree, $copy).EndsWith(' *') -and -not [MdiSmokeNative]::Text($child).EndsWith(' *')) 'Saving a new request establishes its clean baseline'
        Invoke-CommandId 0xE102
    } finally {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
}
