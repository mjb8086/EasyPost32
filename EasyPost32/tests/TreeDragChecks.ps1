# Loaded by SmokeMdi.ps1 -TreeDragOnly. All documents and traffic are synthetic.
function Test-TreeDrag([IntPtr]$Main, [string]$HttpBase, [string]$Screenshot) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class TreeDragInput {
    [StructLayout(LayoutKind.Sequential)] public struct Point { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point point);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr window, ref Point point);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
}
'@
    $client = [MdiSmokeNative]::Client($Main)
    $other = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $otherBody = [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($other, 1004))
    $buildRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\build'))
    $work = Join-Path $buildRoot ('tree-drag-' + [Guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($work) | Out-Null
    $file = Join-Path $work 'drag.dp32.json'
    $oldCursor = New-Object TreeDragInput+Point
    [TreeDragInput]::GetCursorPos([ref]$oldCursor) | Out-Null

    function New-DragRequest([string]$Id, [string]$Name) {
        return [ordered]@{id=$Id; name=$Name; type='request'; request=[ordered]@{
            method='POST'; url=''; headersText=''; body=''; verifyTls=$true}}
    }
    $initial = [ordered]@{format='EasyPost32.collection'; version=1; id='drag-collection'; name='Drag fixture'; variables=@(); items=@(
        (New-DragRequest 'alpha' 'Alpha'), (New-DragRequest 'beta' 'Beta'),
        [ordered]@{id='folder-a'; name='Folder A'; type='folder'; items=@(
            (New-DragRequest 'charlie' 'Charlie'),
            [ordered]@{id='nested'; name='Nested'; type='folder'; items=@((New-DragRequest 'delta' 'Delta'))})},
        [ordered]@{id='folder-b'; name='Folder B'; type='folder'; items=@()},
        [ordered]@{id='folder-c'; name='Folder C'; type='folder'; items=@((New-DragRequest 'echo' 'Echo'))}
    )}
    $longItems = @(for ($i = 1; $i -le 60; ++$i) { New-DragRequest "scroll-$i" "Scroll $i" })
    $initial.items += [ordered]@{id='long-folder'; name='Long folder'; type='folder'; items=$longItems}
    [IO.File]::WriteAllText($file, ($initial | ConvertTo-Json -Depth 40), (New-Object Text.UTF8Encoding $false))

    function Next-Tree([IntPtr]$Item, [int]$Relation) { return [MdiSmokeNative]::Send($tree, 0x110A, $Relation, $Item.ToInt64()) }
    # Ordering checks compare names; dirty-state checks exercise the display suffix.
    function Row-Name([IntPtr]$Item) { return ([MdiSmokeNative]::TreeText($tree, $Item) -replace ' \*$', '') }
    function Find-Row([string]$Label, [IntPtr]$Parent = [IntPtr]::Zero) {
        $item = if ($Parent -eq [IntPtr]::Zero) { Next-Tree ([IntPtr]::Zero) 0 } else { Next-Tree $Parent 4 }
        while ($item -ne [IntPtr]::Zero) {
            if ((Row-Name $item) -ceq $Label) { return $item }
            $child = Find-Row $Label $item
            if ($child -ne [IntPtr]::Zero) { return $child }
            $item = Next-Tree $item 1
        }
        return [IntPtr]::Zero
    }
    function Labels([IntPtr]$Parent) {
        $names = @(); $item = Next-Tree $Parent 4
        while ($item -ne [IntPtr]::Zero) { $names += Row-Name $item; $item = Next-Tree $item 1 }
        return ($names -join '|')
    }
    function Select-Row([string]$Label) {
        $item = Find-Row $Label
        if ($item -eq [IntPtr]::Zero) { throw "Tree row missing: $Label" }
        [MdiSmokeNative]::Send($tree, 0x110B, 9, $item.ToInt64()) | Out-Null
        return $item
    }
    function Pointer([int]$X, [int]$Y) {
        [TreeDragInput]::SetCursorPos($X, $Y) | Out-Null
        [TreeDragInput]::mouse_event(1, 1, 0, 0, [UIntPtr]::Zero)
    }
    function Row-Point([IntPtr]$Item, [string]$Zone = 'Into') {
        $row = [MdiSmokeNative]::TreeBounds($tree, $Item)
        $point = New-Object TreeDragInput+Point
        $point.X = $row.Left + 10
        $point.Y = if ($Zone -eq 'Before') { $row.Top + 1 } elseif ($Zone -eq 'After') { $row.Bottom - 2 } else { [int](($row.Top + $row.Bottom) / 2) }
        [TreeDragInput]::ClientToScreen($tree, [ref]$point) | Out-Null
        return $point
    }
    function Drag-Row([string]$Source, [string]$Target, [string]$Zone = 'Into', [string]$Cancel = '', [int]$Hover = 0, [switch]$Scroll) {
        $sourceItem = Find-Row $Source
        $targetItem = Find-Row $Target
        if ($sourceItem -eq [IntPtr]::Zero -or $targetItem -eq [IntPtr]::Zero) { throw 'Drag row is missing' }
        [MdiSmokeNative]::Send($tree, 0x1114, 0, $sourceItem.ToInt64()) | Out-Null
        [MdiSmokeNative]::Send($tree, 0x1114, 0, $targetItem.ToInt64()) | Out-Null
        $start = Row-Point $sourceItem
        $finish = Row-Point $targetItem $Zone
        Pointer $start.X $start.Y
        [TreeDragInput]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero)
        try {
            Start-Sleep -Milliseconds 70
            Pointer ($start.X + 24) $start.Y
            Start-Sleep -Milliseconds 120
            Assert-Check ([MdiSmokeNative]::Capture($tree) -eq $tree) "Dragging '$Source' captures the tree"
            Pointer $finish.X $finish.Y
            Start-Sleep -Milliseconds ([Math]::Max(100, $Hover))
            if ($Hover) {
                $deadline = [DateTime]::UtcNow.AddSeconds(2)
                do {
                    $expanded = [MdiSmokeNative]::Send($tree, 0x1127, $targetItem.ToInt64(), 0x20).ToInt64()
                    if (($expanded -band 0x20) -ne 0) { break }
                    Start-Sleep -Milliseconds 50
                } while ([DateTime]::UtcNow -lt $deadline)
                Assert-Check (($expanded -band 0x20) -ne 0) 'Hover expands the collapsed destination folder'
            }
            if ($Scroll) {
                $firstVisible = Next-Tree ([IntPtr]::Zero) 5
                $rect = [MdiSmokeNative]::Bounds($tree)
                Pointer ($rect.Left + 80) ($rect.Bottom - 6)
                $deadline = [DateTime]::UtcNow.AddSeconds(2)
                do { Start-Sleep -Milliseconds 50 } while ((Next-Tree ([IntPtr]::Zero) 5) -eq $firstVisible -and [DateTime]::UtcNow -lt $deadline)
                Assert-Check ((Next-Tree ([IntPtr]::Zero) 5) -ne $firstVisible) 'Holding a drag at the lower edge scrolls the tree'
                $scrolled = Next-Tree ([IntPtr]::Zero) 5
                Pointer ($rect.Left + 80) ($rect.Top + 6)
                $deadline = [DateTime]::UtcNow.AddSeconds(2)
                do { Start-Sleep -Milliseconds 50 } while ((Next-Tree ([IntPtr]::Zero) 5) -eq $scrolled -and [DateTime]::UtcNow -lt $deadline)
                Assert-Check ((Next-Tree ([IntPtr]::Zero) 5) -ne $scrolled) 'Holding a drag at the upper edge scrolls back'
            }
            if ($Screenshot -and $Source -eq 'POST  Beta' -and $Target -eq 'Folder B' -and -not $Cancel) {
                $rect = [MdiSmokeNative]::Bounds($Main)
                $bitmap = New-Object Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
                $graphics = [Drawing.Graphics]::FromImage($bitmap); $dc = $graphics.GetHdc()
                try { if (-not [MdiSmokeNative]::PrintWindow($Main, $dc, 2)) { throw 'Drag screenshot failed' } }
                finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
                try { $bitmap.Save([IO.Path]::GetFullPath($Screenshot)) } finally { $bitmap.Dispose() }
            }
            switch ($Cancel) {
                'Escape' { [MdiSmokeNative]::PostMessage($tree, 0x100, [IntPtr]27, [IntPtr]::Zero) | Out-Null; Start-Sleep -Milliseconds 100 }
                'Right' { [TreeDragInput]::mouse_event(8, 0, 0, 0, [UIntPtr]::Zero); [TreeDragInput]::mouse_event(16, 0, 0, 0, [UIntPtr]::Zero) }
                'Capture' { [MdiSmokeNative]::Send($tree, 0x215, 0, 0) | Out-Null }
                'CancelMode' { [MdiSmokeNative]::Send($tree, 0x1F, 0, 0) | Out-Null }
                'Outside' { $rect = [MdiSmokeNative]::Bounds($body); Pointer ($rect.Left + 15) ($rect.Top + 15) }
                'Close' { Invoke-CommandId 0xE102 }
            }
        }
        finally { [TreeDragInput]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero) }
        Start-Sleep -Milliseconds 160
        if ($Cancel -eq 'Close') {
            Assert-Check (-not [MdiSmokeNative]::IsWindow($tree)) 'Closing a collection during a drag safely destroys the tree'
            return
        }
        Assert-Check ([MdiSmokeNative]::Capture($tree) -eq [IntPtr]::Zero) 'Drag releases mouse capture'
    }
    function Read-Saved {
        [MdiSmokeNative]::Send($Main, 0x111, 0xE103, 0) | Out-Null
        return ([IO.File]::ReadAllText($file) | ConvertFrom-Json)
    }
    function Open-Fixture {
        [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE101, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do { $dialog = [MdiSmokeNative]::Dialog($app.Id); Start-Sleep -Milliseconds 25 } while ($dialog -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $deadline)
        if ($dialog -eq [IntPtr]::Zero) { throw 'Open dialog did not appear' }
        $combo = [MdiSmokeNative]::Control($dialog, 1148)
        $edit = [MdiSmokeNative]::FirstClass($combo, 'Edit')
        if ($edit -eq [IntPtr]::Zero) { $edit = [MdiSmokeNative]::Control($dialog, 1152) }
        [MdiSmokeNative]::ReplaceText($edit, $file)
        [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]1, [MdiSmokeNative]::Control($dialog, 1)) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if ([MdiSmokeNative]::IsWindow($dialog)) { throw 'Open dialog did not complete' }
        do {
            $opened = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
            $openedTree = [MdiSmokeNative]::Tree($opened)
            $openedRoot = [MdiSmokeNative]::Send($openedTree, 0x110A, 0, 0)
            if ($openedRoot -ne [IntPtr]::Zero -and [MdiSmokeNative]::TreeText($openedTree, $openedRoot) -ceq 'Drag fixture') { return }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw ('Fixture did not open: ' + [MdiSmokeNative]::StaticText([MdiSmokeNative]::Dialog($app.Id)))
    }
    try {
        Open-Fixture
        $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        $tree = [MdiSmokeNative]::Tree($child)
        $body = [MdiSmokeNative]::Control($child, 1004)
        $headers = [MdiSmokeNative]::Control($child, 1003)
        $url = [MdiSmokeNative]::Control($child, 1001)
        $summary = [MdiSmokeNative]::Control($child, 1007)
        $responseBody = [MdiSmokeNative]::Control($child, 1009)
        [MdiSmokeNative]::ShowWindow($Main, 9) | Out-Null
        [MdiSmokeNative]::MoveWindow($Main, 30, 30, 1100, 680, $true) | Out-Null
        [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
        [TreeDragInput]::SetWindowPos($Main, [IntPtr](-1), 0, 0, 0, 0, 0x43) | Out-Null
        [TreeDragInput]::SetForegroundWindow($Main) | Out-Null
        Pointer 300 42
        [TreeDragInput]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero)
        [TreeDragInput]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
        [MdiSmokeNative]::Send($tree, 0x1102, 1, (Find-Row 'Long folder').ToInt64()) | Out-Null
        Select-Row 'POST  Alpha' | Out-Null
        $raw = " {`r`n`t`"keep`" : [ 1,  2 ]`r`n}`r`n  "
        $rawHeaders = "X-Repeat: one`r`nX-Repeat: two`r`nUnfinished header  "
        [MdiSmokeNative]::ReplaceText($body, $raw)
        [MdiSmokeNative]::ReplaceText($headers, $rawHeaders)
        Assert-Check ([MdiSmokeNative]::TreeText($tree, (Find-Row 'POST  Alpha')).EndsWith(' *')) 'Unsaved request edits are marked before dragging'
        Drag-Row 'POST  Alpha' 'POST  Beta' 'After'
        Assert-Check ((Labels (Next-Tree ([IntPtr]::Zero) 0)).StartsWith('POST  Beta|POST  Alpha|')) 'Dropping below a request reorders siblings'
        Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $raw -and [MdiSmokeNative]::ControlText($headers) -ceq $rawHeaders) 'Drag preserves exact unsaved body and header edits'
        Assert-Check (([MdiSmokeNative]::Send($tree, 0x1127, (Find-Row 'Long folder').ToInt64(), 0x20).ToInt64() -band 0x20) -eq 0) 'Moving a request preserves unrelated collapsed folders'
        Drag-Row 'POST  Alpha' 'POST  Beta' 'Before'
        Assert-Check ((Labels (Next-Tree ([IntPtr]::Zero) 0)).StartsWith('POST  Alpha|POST  Beta|')) 'Dropping above a request reorders back'
        Drag-Row 'POST  Alpha' 'Folder B'
        Assert-Check ((Labels (Find-Row 'Folder B')) -ceq 'POST  Alpha') 'Dropping into an empty folder moves the request'
        Drag-Row 'POST  Alpha' 'POST  Charlie' 'Before'
        Assert-Check ((Labels (Find-Row 'Folder A')).StartsWith('POST  Alpha|POST  Charlie|')) 'Cross-folder insertion places the request before its target'
        Drag-Row 'POST  Alpha' 'Nested'
        Assert-Check ((Labels (Find-Row 'Nested')) -ceq 'POST  Delta|POST  Alpha') 'Dropping into a nested folder appends in order'
        Drag-Row 'POST  Alpha' 'Drag fixture'
        Assert-Check ((Labels (Next-Tree ([IntPtr]::Zero) 0)).EndsWith('|POST  Alpha')) 'Dropping on the root moves the request back to the top level'
        foreach ($cancel in @('Escape', 'Right', 'Capture', 'CancelMode', 'Outside')) {
            Drag-Row 'POST  Alpha' 'Folder B' -Cancel $cancel
            Assert-Check ((Labels (Find-Row 'Folder B')) -ceq '' -and (Labels (Next-Tree ([IntPtr]::Zero) 0)).EndsWith('|POST  Alpha')) "$cancel cancels without moving the request"
        }
        [MdiSmokeNative]::Send($tree, 0x1102, 1, (Find-Row 'Folder C').ToInt64()) | Out-Null
        Drag-Row 'POST  Alpha' 'Folder C' -Hover 850
        Assert-Check ((Labels (Find-Row 'Folder C')) -ceq 'POST  Echo|POST  Alpha') 'Drop after hover moves into the expanded folder'
        Drag-Row 'POST  Beta' 'Folder B'
        $saved = Read-Saved
        Assert-Check ($saved.items[0].id -ceq 'folder-a' -and $saved.items[1].items[0].id -ceq 'beta' -and
            $saved.items[2].items[1].id -ceq 'alpha' -and $saved.items[2].items[1].request.body -ceq $raw -and
            $saved.items[2].items[1].request.headersText -ceq $rawHeaders) 'Saving retains moved IDs, exact edits, folder membership and sibling order'
        Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($other, 1004)) -ceq $otherBody) 'Dragging leaves another collection independent'
        Invoke-CommandId 0xE102
        Open-Fixture
        $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
        $tree = [MdiSmokeNative]::Tree($child)
        $body = [MdiSmokeNative]::Control($child, 1004)
        $headers = [MdiSmokeNative]::Control($child, 1003)
        $url = [MdiSmokeNative]::Control($child, 1001)
        $summary = [MdiSmokeNative]::Control($child, 1007)
        $responseBody = [MdiSmokeNative]::Control($child, 1009)
        [MdiSmokeNative]::Send($tree, 0x1102, 1, (Find-Row 'Long folder').ToInt64()) | Out-Null
        Select-Row 'POST  Alpha' | Out-Null
        Assert-Check ((Labels (Find-Row 'Folder C')) -ceq 'POST  Echo|POST  Alpha' -and [MdiSmokeNative]::ControlText($body) -ceq $raw) 'Closing and reopening preserves the dragged hierarchy and request data'
        if ($HttpBase) {
            [MdiSmokeNative]::ReplaceText($url, "$HttpBase/slow-inspect")
            [MdiSmokeNative]::ReplaceText($headers, "X-Repeat: one`r`nX-Repeat: two")
            Invoke-CommandId 32771
            Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Sending')) 'Loopback request is pending before dragging'
            Drag-Row 'POST  Alpha' 'Folder B'
            $deadline = [DateTime]::UtcNow.AddSeconds(8)
            while ([MdiSmokeNative]::ControlText($summary).StartsWith('Sending') -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
            $response = [MdiSmokeNative]::ControlText($responseBody) | ConvertFrom-Json
            $expectedHex = [BitConverter]::ToString([Text.Encoding]::UTF8.GetBytes($raw)).Replace('-', '').ToLowerInvariant()
            Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('HTTP 200') -and $response.body_hex -ceq $expectedHex) 'Moving a pending request preserves its worker and exact completed response'
            $previousResponse = [MdiSmokeNative]::ControlText($responseBody)
            Drag-Row 'POST  Alpha' 'POST  Beta' 'Before'
            Assert-Check ([MdiSmokeNative]::ControlText($responseBody) -ceq $previousResponse) 'Reordering a completed request retains its response'
        }
        Drag-Row 'POST  Beta' 'Long folder' -Hover 850 -Scroll -Cancel Escape
        Assert-Check ((Labels (Find-Row 'Folder B')).Contains('POST  Beta')) 'Cancelling after edge scrolling retains the original folder'
        if ($HttpBase) {
            Select-Row 'POST  Alpha' | Out-Null
            Invoke-CommandId 32771
            Assert-Check ([MdiSmokeNative]::ControlText($summary).StartsWith('Sending')) 'A request can be pending while its collection is dragged closed'
        }
        Drag-Row 'POST  Alpha' 'Folder A' -Cancel Close
        Assert-Check ([MdiSmokeNative]::IsWindow($other)) 'Closing the dragged collection preserves the other collection'
    }
    finally {
        [TreeDragInput]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
        [TreeDragInput]::SetWindowPos($Main, [IntPtr](-2), 0, 0, 0, 0, 0x13) | Out-Null
        [TreeDragInput]::SetCursorPos($oldCursor.X, $oldCursor.Y) | Out-Null
        $resolved = [IO.Path]::GetFullPath($work)
        if ([IO.Path]::GetDirectoryName($resolved) -eq $buildRoot -and [IO.Path]::GetFileName($resolved).StartsWith('tree-drag-')) {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
}
