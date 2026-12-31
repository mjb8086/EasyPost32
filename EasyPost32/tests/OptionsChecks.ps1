function Test-AppOptions([IntPtr]$Main, [string]$Executable, [string]$HttpBase, [string]$Screenshot) {
    $file = Join-Path $env:LOCALAPPDATA 'EasyPost32/options.json'
    function Wait-OptionsDialog([int]$Control = 1236) {
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            $dialog = [MdiSmokeNative]::Dialog($app.Id)
            if ($dialog -ne [IntPtr]::Zero -and [MdiSmokeNative]::Control($dialog, $Control) -ne [IntPtr]::Zero -and
                ($Control -gt 2 -or [MdiSmokeNative]::Control($dialog, 1236) -eq [IntPtr]::Zero)) { return $dialog }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $deadline)
        throw "Expected Options dialog/control $Control did not appear: $([MdiSmokeNative]::Text($dialog)); $([MdiSmokeNative]::ControlClasses($dialog)); $([MdiSmokeNative]::StaticText($dialog))"
    }
    function Show-Options {
        [MdiSmokeNative]::PostMessage($script:main, 0x111, [IntPtr]32791, [IntPtr]::Zero) | Out-Null
        return Wait-OptionsDialog
    }
    function Select-Agent([IntPtr]$Dialog, [int]$Index) {
        $combo = [MdiSmokeNative]::Control($Dialog, 1236)
        [MdiSmokeNative]::Send($combo, 0x14E, $Index, 0) | Out-Null
        [MdiSmokeNative]::Send($Dialog, 0x111, (0x10000 -bor 1236), $combo.ToInt64()) | Out-Null
    }
    function Close-Options([IntPtr]$Dialog, [int]$Button = 2) {
        [MdiSmokeNative]::PostMessage($Dialog, 0x111, [IntPtr]$Button, [IntPtr]::Zero) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        while ([MdiSmokeNative]::IsWindow($Dialog) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
        if ([MdiSmokeNative]::IsWindow($Dialog)) { throw 'Options dialog did not close' }
    }
    function Restart-OptionsApp {
        Invoke-CommandId 0xE141
        if (-not $app.WaitForExit(5000) -or $app.ExitCode -ne 0) { throw 'Options application did not exit' }
        $script:app = Start-Process -FilePath (Resolve-Path -LiteralPath $Executable).Path -WindowStyle Hidden -PassThru
        $deadline = [DateTime]::UtcNow.AddSeconds(10)
        do {
            $script:main = [MdiSmokeNative]::MainWindow($app.Id)
            if ($script:main -ne [IntPtr]::Zero -and [MdiSmokeNative]::Control($script:main, 1001) -ne [IntPtr]::Zero) { return }
            Start-Sleep -Milliseconds 50
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Options application did not restart'
    }
    function Assert-WireAgent([string]$Expected, [string]$Headers = '') {
        if (-not $HttpBase) { return }
        if (([Uri]$HttpBase).Host -ne '127.0.0.1') { throw 'Options checks require loopback' }
        $child = [MdiSmokeNative]::Send([MdiSmokeNative]::Client($script:main), 0x229, 0, 0)
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($child, 1001), "$HttpBase/inspect")
        [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($child, 1003), $Headers)
        $send = [MdiSmokeNative]::Control($child, 1002)
        [MdiSmokeNative]::Send($send, 0xF5, 0, 0) | Out-Null
        $deadline = [DateTime]::UtcNow.AddSeconds(5)
        do {
            Start-Sleep -Milliseconds 25
            $summary = [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($child, 1007))
        } while ($summary -notmatch '^HTTP' -and [DateTime]::UtcNow -lt $deadline)
        $wire = [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($child, 1009)) | ConvertFrom-Json
        $values = @($wire.headers | Where-Object { $_[0] -ceq 'user-agent' } | ForEach-Object { $_[1] })
        $matches = if ($Expected -eq '') { $values.Count -eq 0 } else { $values.Count -eq 1 -and $values[0] -ceq $Expected }
        Assert-Check $matches "Outgoing request uses the expected User-Agent '$Expected'"
    }
    $dialog = Show-Options
    $combo = [MdiSmokeNative]::Control($dialog, 1236)
    $edit = [MdiSmokeNative]::Control($dialog, 1237)
    $default = [MdiSmokeNative]::ControlText($edit)
    Assert-Check ($default.StartsWith('EasyPost32/') -and $default.Length -gt 11) 'Options default to a derived EasyPost32 build version'
    Assert-Check ([MdiSmokeNative]::Send($combo, 0x146, 0, 0).ToInt64() -eq 11) 'Options contain all eleven requested User-Agent presets'
    if ($Screenshot) {
        Add-Type -AssemblyName System.Drawing
        $bounds = [MdiSmokeNative]::Bounds($dialog)
        $bitmap = New-Object Drawing.Bitmap ($bounds.Right - $bounds.Left), ($bounds.Bottom - $bounds.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        $dc = $graphics.GetHdc()
        try { if (-not [MdiSmokeNative]::PrintWindow($dialog, $dc, 2)) { throw 'Options capture failed' } }
        finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
        try { $bitmap.Save([IO.Path]::GetFullPath($Screenshot), [Drawing.Imaging.ImageFormat]::Png) }
        finally { $bitmap.Dispose() }
    }
    foreach ($index in 0..9) {
        Select-Agent $dialog $index
        Assert-Check ([MdiSmokeNative]::ControlText($edit).Length -gt 0) "Preset $index fills the editable User-Agent field"
    }
    Select-Agent $dialog 10
    Assert-Check ([MdiSmokeNative]::ControlText($edit) -ceq '') 'Choosing Custom clears the User-Agent field'
    [MdiSmokeNative]::ReplaceText($edit, 'Options/gui-test')
    [MdiSmokeNative]::Send($dialog, 0x111, 1238, 0) | Out-Null
    $saved = [IO.File]::ReadAllText($file) | ConvertFrom-Json
    Assert-Check ($saved.userAgent -ceq 'Options/gui-test' -and $saved.userAgentPreset -ceq 'custom' -and -not [MdiSmokeNative]::IsWindowEnabled([MdiSmokeNative]::Control($dialog, 1238))) 'Apply saves custom text and disables Apply until another edit'
    [MdiSmokeNative]::ReplaceText($edit, 'cancel this edit')
    Close-Options $dialog
    Assert-Check (([IO.File]::ReadAllText($file) | ConvertFrom-Json).userAgent -ceq 'Options/gui-test') 'Cancel retains the last applied options'
    Assert-WireAgent 'Options/gui-test'
    Assert-WireAgent 'Explicit/gui-test' 'uSeR-aGeNt: Explicit/gui-test'
    $dialog = Show-Options
    [MdiSmokeNative]::ReplaceText([MdiSmokeNative]::Control($dialog, 1237), 'failed save')
    $lock = [IO.File]::Open($file, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    try {
        [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]1238, [IntPtr]::Zero) | Out-Null
        $failure = Wait-OptionsDialog 2
        Assert-Check ([MdiSmokeNative]::StaticText($failure).Contains('retained')) 'A failed options save reports that the previous file was retained'
        [MdiSmokeNative]::PostMessage($failure, 0x111, [IntPtr]2, [IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 75
    } finally { $lock.Dispose() }
    Close-Options $dialog
    Assert-Check (([IO.File]::ReadAllText($file) | ConvertFrom-Json).userAgent -ceq 'Options/gui-test') 'A failed options save preserves the previous persisted agent'
    Assert-WireAgent 'Options/gui-test'
    $dialog = Show-Options
    Select-Agent $dialog 10
    [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]1238, [IntPtr]::Zero) | Out-Null
    $warning = Wait-OptionsDialog 6
    Assert-Check ([MdiSmokeNative]::StaticText($warning).Contains('empty')) 'Applying an empty agent shows a warning with a choice'
    [MdiSmokeNative]::PostMessage($warning, 0x111, [IntPtr]7, [IntPtr]::Zero) | Out-Null # No
    Start-Sleep -Milliseconds 75
    Assert-Check (([IO.File]::ReadAllText($file) | ConvertFrom-Json).userAgent -ceq 'Options/gui-test') 'Declining the warning leaves applied settings unchanged'
    [MdiSmokeNative]::PostMessage($dialog, 0x111, [IntPtr]1238, [IntPtr]::Zero) | Out-Null
    $warning = Wait-OptionsDialog 6
    [MdiSmokeNative]::PostMessage($warning, 0x111, [IntPtr]6, [IntPtr]::Zero) | Out-Null # Yes
    Start-Sleep -Milliseconds 100
    Close-Options $dialog
    Assert-Check (([IO.File]::ReadAllText($file) | ConvertFrom-Json).userAgent -ceq '') 'The user can explicitly apply an empty agent'
    Assert-WireAgent ''
    Restart-OptionsApp
    $dialog = Show-Options
    Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1237)) -ceq '' -and [MdiSmokeNative]::Send([MdiSmokeNative]::Control($dialog, 1236), 0x147, 0, 0).ToInt64() -eq 10) 'The empty custom choice survives a restart'
    Select-Agent $dialog 0
    Close-Options $dialog 1
    Assert-WireAgent $default
    Restart-OptionsApp
    $dialog = Show-Options
    Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1237)) -ceq $default) 'The application agent survives a restart'
    Close-Options $dialog
    $normalIcon = [MdiSmokeNative]::Send($script:main, 0x7F, 1, 0) # WM_GETICON / ICON_BIG
    $normalSmall = [MdiSmokeNative]::Send($script:main, 0x7F, 0, 0)
    $dialog = Show-Options
    Select-Agent $dialog 9
    $ieIcon = [MdiSmokeNative]::Send($script:main, 0x7F, 1, 0)
    Assert-Check ($ieIcon -ne [IntPtr]::Zero -and $ieIcon -ne $normalIcon -and [MdiSmokeNative]::Send($script:main, 0x7F, 0, 0) -ne $normalSmall) 'Selecting IE6 previews both window icon sizes using the committed IE resource'
    Close-Options $dialog
    Assert-Check ([MdiSmokeNative]::Send($script:main, 0x7F, 1, 0) -eq $normalIcon) 'Cancelling Options restores its previously applied window icon'
    $dialog = Show-Options
    Select-Agent $dialog 9
    Close-Options $dialog 1
    Assert-Check ([MdiSmokeNative]::Send($script:main, 0x7F, 1, 0) -eq $ieIcon) 'Applying IE6 keeps its icon for the running instance'
    Assert-WireAgent 'Mozilla/4.0 (compatible; MSIE 6.0; Windows NT 5.1)'
    $saved = [IO.File]::ReadAllText($file) | ConvertFrom-Json
    Assert-Check (@($saved.PSObject.Properties).Count -eq 3 -and $saved.userAgentPreset -ceq 'ie6') 'IE6 persists as an agent choice without persisting icon state'
    Restart-OptionsApp
    $normalIcon = [MdiSmokeNative]::Send($script:main, 0x7F, 1, 0)
    $dialog = Show-Options
    Assert-Check ([MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1237)).Contains('MSIE 6.0')) 'The IE6 agent survives a restart'
    Select-Agent $dialog 9
    Assert-Check ([MdiSmokeNative]::Send($script:main, 0x7F, 1, 0) -ne $normalIcon) 'Restart uses the normal icon until IE6 is explicitly selected again'
    Close-Options $dialog
    Invoke-CommandId 0xE102
    $dialog = Show-Options
    Assert-Check ([MdiSmokeNative]::IsWindow($dialog)) 'Application Options remain available without any collections open'
    Close-Options $dialog
}
