# Uses only synthetic collections and the smoke runner's private LOCALAPPDATA.
function Test-RecentFiles([IntPtr]$Main, [string]$WorkDirectory, [string]$Executable) {
    [MdiSmokeNative]::ShowWindow($Main, 9) | Out-Null
    $client = [MdiSmokeNative]::Client($Main)
    $preferences = Join-Path $env:LOCALAPPDATA 'EasyPost32\recent-files.json'
    $fileA = Join-Path $WorkDirectory ('recent caf' + [char]0xE9 + ' & A.dp32.json')
    $fileB = Join-Path $WorkDirectory 'recent-B.dp32.json'
    function Wait-RecentDialog {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero) { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Expected recent-files dialog did not appear'
    }
    function Close-RecentDialog([IntPtr]$Dialog, [int]$Button = 1) {
        [MdiSmokeNative]::PostMessage($Dialog, 0x111, [IntPtr]$Button, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($Dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if ([MdiSmokeNative]::IsWindow($Dialog)) { throw ('Recent-files dialog did not close: ' + [MdiSmokeNative]::Text($Dialog) + '; ' + [MdiSmokeNative]::StaticText($Dialog) + '; ' + [MdiSmokeNative]::ControlClasses($Dialog)) }
    }
    function File-Command([int]$Command, [string]$Path, [switch]$ExpectError) {
        [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]$Command, [IntPtr]::Zero) | Out-Null
        $dialog = Wait-RecentDialog
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $combo = [MdiSmokeNative]::Control($dialog, 1148)
            $edit = if ($combo -ne [IntPtr]::Zero) { [MdiSmokeNative]::FirstClass($combo, 'Edit') } else { [MdiSmokeNative]::Control($dialog, 1152) }
            if ($edit -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        if ($edit -eq [IntPtr]::Zero) { throw 'File-name edit was not found' }
        [MdiSmokeNative]::ReplaceText($edit, $Path)
        $typedPath = [MdiSmokeNative]::ControlText($edit)
        $dialogCaption = [MdiSmokeNative]::Text($dialog)
        Close-RecentDialog $dialog
        if ($ExpectError) { return Wait-RecentDialog }
        do {
            $active = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
            if ([MdiSmokeNative]::Text($active) -ceq [IO.Path]::GetFileName($Path)) { return $active }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        $currentDialog = [MdiSmokeNative]::Dialog($app.Id)
        throw ('The requested collection did not become active. Title: ' + [MdiSmokeNative]::Text($active) + '; typed path: ' + $typedPath + '; picker: ' + $dialogCaption + '; saved: ' + (Test-Path -LiteralPath $Path) + '; dialog: ' + [MdiSmokeNative]::StaticText($currentDialog))
    }
    function Recent-Menu {
        $root = [MdiSmokeNative]::GetMenu($Main)
        $fileMenu = [MdiSmokeNative]::GetSubMenu($root, 0)
        [MdiSmokeNative]::Send($Main, 0x117, $fileMenu.ToInt64(), 0) | Out-Null
        for ($index = 0; $index -lt [MdiSmokeNative]::GetMenuItemCount($fileMenu); ++$index) {
            if ([MdiSmokeNative]::MenuText($fileMenu, $index).Replace('&', '') -eq 'Recent') {
                $menu = [MdiSmokeNative]::GetSubMenu($fileMenu, $index)
                [MdiSmokeNative]::Send($Main, 0x117, $menu.ToInt64(), $index) | Out-Null
                return $menu
            }
        }
        throw 'File > Recent submenu was not found'
    }
    function Recent-Paths {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            try {
                # Read one complete snapshot without preventing atomic replacement.
                $stream = [IO.File]::Open($preferences, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
                $reader = New-Object IO.StreamReader $stream, ([Text.Encoding]::UTF8)
                try { $text = $reader.ReadToEnd() } finally { $reader.Dispose() }
                return ,@(($text | ConvertFrom-Json).files)
            } catch [IO.IOException] {
                if ([DateTime]::UtcNow -ge $deadline) { throw }
                Start-Sleep -Milliseconds 25
            }
        } while ($true)
    }
    function Wait-RecentCount([int]$Count) {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            if ((Test-Path -LiteralPath $preferences) -and (Recent-Paths).Count -eq $Count) { return }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Recent files did not contain $Count entries"
    }
    function Restart-RecentApp {
        Invoke-CommandId 0xE141
        if (-not $app.WaitForExit(5000) -or $app.ExitCode -ne 0) { throw 'Recent-files test application did not exit normally' }
        $script:app = Start-Process -FilePath (Resolve-Path -LiteralPath $Executable).Path -WindowStyle Hidden -PassThru
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        do {
            $script:main = [MdiSmokeNative]::MainWindow($app.Id)
            if ($script:main -ne [IntPtr]::Zero -and @([MdiSmokeNative]::Children([MdiSmokeNative]::Client($script:main))).Count -eq 1) {
                [MdiSmokeNative]::ShowWindow($script:main, 9) | Out-Null
                return
            }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Recent-files test application did not restart'
    }

    $menu = Recent-Menu
    Assert-Check ([MdiSmokeNative]::GetMenuItemCount($menu) -eq 1 -and [MdiSmokeNative]::MenuText($menu, 0) -ceq '(No recent files)' -and ([MdiSmokeNative]::GetMenuState($menu, 0xE110, 0) -band 3) -ne 0) 'File > Recent starts with a disabled empty-list entry'
    Assert-Check (-not (Test-Path -LiteralPath $preferences)) 'Launching and opening Recent does not create a preference file'
    $a = File-Command 0xE104 $fileA
    Wait-RecentCount 1
    Assert-Check ((Recent-Paths)[0] -ceq $fileA) 'Successful Save As adds the collection with its exact Unicode path'
    $b = File-Command 0xE104 $fileB
    Wait-RecentCount 2
    Assert-Check ((Recent-Paths)[0] -ceq $fileB -and (Recent-Paths)[1] -ceq $fileA) 'Save As remembers both files with the newest first'
    $a = File-Command 0xE101 $fileA
    Assert-Check ((Recent-Paths)[0] -ceq $fileA -and (Recent-Paths).Count -eq 2) 'Open promotes an existing recent entry without duplicating it'
    $menu = Recent-Menu
    Assert-Check ([MdiSmokeNative]::GetMenuItemCount($menu) -eq 2 -and [MdiSmokeNative]::MenuText($menu, 0).Contains('&& A.dp32.json')) 'Native recent menu lists files and escapes ampersands in names'
    $before = @([MdiSmokeNative]::Children($client)).Count
    Invoke-CommandId 0xE111
    Assert-Check ([MdiSmokeNative]::Send($client, 0x229, 0, 0) -eq $b -and @([MdiSmokeNative]::Children($client)).Count -eq $before -and (Recent-Paths)[0] -ceq $fileB) 'Selecting Recent activates an already-open collection and promotes it'
    Invoke-CommandId 0xE102
    Invoke-CommandId 0xE110
    Assert-Check ([MdiSmokeNative]::Text([MdiSmokeNative]::Send($client, 0x229, 0, 0)) -ceq [IO.Path]::GetFileName($fileB)) 'Selecting Recent reopens a closed collection'
    $invalid = Join-Path $WorkDirectory 'invalid.dp32.json'
    [IO.File]::WriteAllText($invalid, '{')
    $errorDialog = File-Command 0xE101 $invalid -ExpectError
    $errorButton = if ([MdiSmokeNative]::Control($errorDialog, 1) -ne [IntPtr]::Zero) { 1 } else { 2 }
    Close-RecentDialog $errorDialog $errorButton
    Assert-Check ((Recent-Paths).Count -eq 2 -and -not ((Recent-Paths) -contains $invalid)) 'Failed Open does not add an invalid collection to Recent'
    $fixture = [IO.File]::ReadAllText($fileA)
    for ($index = 1; $index -le 8; ++$index) {
        $path = Join-Path $WorkDirectory "extra-$index.dp32.json"
        [IO.File]::WriteAllText($path, $fixture)
        File-Command 0xE101 $path | Out-Null
    }
    $menu = Recent-Menu
    Assert-Check ((Recent-Paths).Count -eq 8 -and [MdiSmokeNative]::GetMenuItemCount($menu) -eq 8 -and (Recent-Paths)[0].EndsWith('extra-8.dp32.json') -and -not ((Recent-Paths) -contains $fileA)) 'The recent menu retains only the eight newest collection paths'
    File-Command 0xE101 $fileA | Out-Null
    Assert-Check ((Recent-Paths)[0] -ceq $fileA -and (Recent-Paths).Count -eq 8) 'Opening an already-open evicted file restores it as the newest entry'
    $savedOrder = (Recent-Paths) -join '|'
    $root = [IO.File]::ReadAllText($preferences) | ConvertFrom-Json
    Assert-Check (@($root.PSObject.Properties).Count -eq 3 -and $root.format -ceq 'EasyPost32.recentFiles' -and $root.version -eq 1) 'Recent preferences contain only format, version and file paths'
    Restart-RecentApp
    $Main = $script:main
    $client = [MdiSmokeNative]::Client($Main)
    $menu = Recent-Menu
    Assert-Check ([MdiSmokeNative]::GetMenuItemCount($menu) -eq 8 -and ((Recent-Paths) -join '|') -ceq $savedOrder) 'Recent files and their order survive an application restart'
    Assert-Check (@([MdiSmokeNative]::Children($client)).Count -eq 1 -and [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($Main, 1001)) -ceq '') 'Startup keeps a blank collection instead of reopening recent files'
    [IO.File]::Delete($fileA)
    [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE110, [IntPtr]::Zero) | Out-Null
    $errorDialog = Wait-RecentDialog
    $errorButton = if ([MdiSmokeNative]::Control($errorDialog, 1) -ne [IntPtr]::Zero) { 1 } else { 2 }
    Close-RecentDialog $errorDialog $errorButton
    Wait-RecentCount 7
    $menu = Recent-Menu
    Assert-Check ([MdiSmokeNative]::GetMenuItemCount($menu) -eq 7 -and -not ((Recent-Paths) -contains $fileA)) 'A missing recent file reports an error and is removed from the saved list'
    Invoke-CommandId 0xE102
    $menu = Recent-Menu
    Assert-Check ([MdiSmokeNative]::GetMenuItemCount($menu) -eq 7 -and @([MdiSmokeNative]::Children($client)).Count -eq 0) 'File > Recent remains available with no collection windows open'
    Invoke-CommandId 0xE110
    Assert-Check (@([MdiSmokeNative]::Children($client)).Count -eq 1 -and [MdiSmokeNative]::Text([MdiSmokeNative]::Send($client, 0x229, 0, 0)).StartsWith('extra-8')) 'The main-frame recent menu opens a collection normally'
}
