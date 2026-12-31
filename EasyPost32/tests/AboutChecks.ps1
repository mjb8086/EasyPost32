# Drive the shipped About dialog and compare its embedded text to the repository files.
function Test-AboutDialog([IntPtr]$Main, [string]$Screenshot) {
    $repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    function Open-About {
        [MdiSmokeNative]::PostMessage($Main, 0x111, [IntPtr]0xE140, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero -and [MdiSmokeNative]::Text($dialog) -ceq 'About EasyPost32') { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'About dialog did not open'
    }
    function Close-About([IntPtr]$Dialog, [int]$Command) {
        [MdiSmokeNative]::PostMessage($Dialog, 0x111, [IntPtr]$Command, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($Dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        Assert-Check (-not [MdiSmokeNative]::IsWindow($Dialog) -and [MdiSmokeNative]::IsWindowEnabled($Main)) 'Closing About returns to the main window'
    }
    function Capture-About([IntPtr]$Dialog, [string]$Path) {
        if (-not $Path) { return }
        Add-Type -AssemblyName System.Drawing
        [MdiSmokeNative]::ShowWindow($Dialog, 5) | Out-Null
        [MdiSmokeNative]::UpdateWindow($Dialog) | Out-Null
        $rect = [MdiSmokeNative]::Bounds($Dialog)
        $bitmap = New-Object Drawing.Bitmap ($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        $dc = $graphics.GetHdc()
        try { if (-not [MdiSmokeNative]::PrintWindow($Dialog, $dc, 2)) { throw 'About capture failed' } }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        try { $bitmap.Save([IO.Path]::GetFullPath($Path), [Drawing.Imaging.ImageFormat]::Png) }
        finally { $bitmap.Dispose() }
    }

    $dialog = Open-About
    $tabs = [MdiSmokeNative]::Control($dialog, 1228)
    $notes = [MdiSmokeNative]::Control($dialog, 1229)
    $licence = [MdiSmokeNative]::Control($dialog, 1230)
    $icon = [MdiSmokeNative]::Control($dialog, 1224)
    $website = [MdiSmokeNative]::Control($dialog, 1226)
    Assert-Check (-not [MdiSmokeNative]::IsWindowEnabled($Main)) 'About is a native modal dialog'
    Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1225)) -ceq 'EasyPost32 by Software4Casuals') 'About shows the requested product and publisher'
    Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1227)) -ceq 'MADE WITH MELLOW ENTHUSIASM BY MJB') 'About shows the all-caps author credit'
    Assert-Check ([MdiSmokeNative]::FirstClass($dialog, 'SysLink') -eq $website -and [MdiSmokeNative]::ControlText($website) -ceq '<a href="https://www.4casuals.com/easypost32">Official Website @ 4Casuals</a>    <a href="https://github.com/mjb8086/EasyPost32">GitHub</a>') 'About shows both labelled native links on the same row with the requested destinations'
    Assert-Check ([MdiSmokeNative]::Send($icon, 0x171, 0, 0) -ne [IntPtr]::Zero -and [MdiSmokeNative]::Bounds($icon).Right -lt [MdiSmokeNative]::Bounds($tabs).Left) 'The postbox icon is loaded to the left of the tabs'
    Assert-Check ([MdiSmokeNative]::Send($tabs, 0x1304, 0, 0).ToInt64() -eq 2 -and [MdiSmokeNative]::IsWindowVisible($notes) -and -not [MdiSmokeNative]::IsWindowVisible($licence)) 'About opens on Release Notes with a separate licence tab'
    Assert-Check ([MdiSmokeNative]::GetNextDlgTabItem($dialog, $website, $false) -eq $tabs -and [MdiSmokeNative]::GetNextDlgTabItem($dialog, $tabs, $false) -eq $notes) 'Tab order leads from the website to the tabs and visible text'
    $sourceNotes = [IO.File]::ReadAllText((Join-Path $repoRoot 'RELEASE_NOTES.txt')).Replace("`r`n", "`n")
    $sourceLicence = [IO.File]::ReadAllText((Join-Path $repoRoot 'LICENSE')).Replace("`r`n", "`n")
    Assert-Check ([MdiSmokeNative]::ControlText($notes).Replace("`r`n", "`n") -ceq $sourceNotes) 'Release Notes exactly matches the UTF-8 repository-root file embedded at build time'
    Assert-Check ([MdiSmokeNative]::ControlText($licence).Replace("`r`n", "`n") -ceq $sourceLicence -and $sourceLicence.Length -gt 32767) 'The full GPLv3 licence is embedded without the native edit length truncation'
    foreach ($control in @($notes, $licence)) {
        $original = [MdiSmokeNative]::ControlText($control)
        [MdiSmokeNative]::Send($control, 0xB1, 0, -1) | Out-Null # Select all, then attempt normal typed input.
        [MdiSmokeNative]::Send($control, 0x102, 88, 0) | Out-Null
        Assert-Check ([MdiSmokeNative]::ControlText($control) -ceq $original) 'About text can be selected and rejects typed edits'
        [MdiSmokeNative]::Send($control, 0xB1, 0, 0) | Out-Null
    }
    Capture-About $dialog $Screenshot
    [MdiSmokeNative]::Send($tabs, 0x100, 0x27, 0) | Out-Null
    [MdiSmokeNative]::Send($tabs, 0x101, 0x27, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($tabs, 0x130B, 0, 0).ToInt64() -eq 1 -and [MdiSmokeNative]::IsWindowVisible($licence) -and -not [MdiSmokeNative]::IsWindowVisible($notes)) 'Keyboard navigation opens the GPLv3 licence tab'
    Assert-Check ([MdiSmokeNative]::GetNextDlgTabItem($dialog, $tabs, $false) -eq $licence) 'Keyboard focus skips the hidden release-notes view on the licence tab'
    [MdiSmokeNative]::Send($licence, 0xB6, 0, 10000) | Out-Null # EM_LINESCROLL to the end.
    Assert-Check ([MdiSmokeNative]::Send($licence, 0xCE, 0, 0).ToInt64() -gt 100) 'The long licence view scrolls to its final sections'
    if ($Screenshot) {
        $licencePath = Join-Path ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($Screenshot))) ([IO.Path]::GetFileNameWithoutExtension($Screenshot) + '-licence.png')
        Capture-About $dialog $licencePath
    }
    [MdiSmokeNative]::Send($tabs, 0x100, 0x25, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::IsWindowVisible($notes) -and [MdiSmokeNative]::ControlText($notes).Replace("`r`n", "`n") -ceq $sourceNotes) 'Returning to Release Notes preserves its text'
    Close-About $dialog 1
    $dialog = Open-About
    Assert-Check ([MdiSmokeNative]::Send([MdiSmokeNative]::Control($dialog, 1228), 0x130B, 0, 0).ToInt64() -eq 0) 'Reopening About starts on Release Notes'
    Close-About $dialog 2
}
