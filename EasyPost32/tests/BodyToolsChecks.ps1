# Exercise the real keyboard loop and native controls in a private application.
function Test-BodyTools([IntPtr]$Main) {
    $client = [MdiSmokeNative]::Client($Main)
    $child = [MdiSmokeNative]::Send($client, 0x229, 0, 0)
    $body = [MdiSmokeNative]::Control($child, 1004)
    $form = [MdiSmokeNative]::GetParent($body)
    $tree = [MdiSmokeNative]::Tree($child)
    $root = [MdiSmokeNative]::Send($tree, 0x110A, 0, 0)
    $first = [MdiSmokeNative]::Send($tree, 0x110A, 4, $root.ToInt64())
    $second = [MdiSmokeNative]::Send($tree, 0x110A, 1, $first.ToInt64())
    [MdiSmokeNative]::MoveWindow($Main, 20, 20, 1200, 800, $true) | Out-Null
    [MdiSmokeNative]::ShowWindow($Main, 5) | Out-Null
    [MdiSmokeNative]::SetForegroundWindow($Main) | Out-Null
    [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
    [MdiSmokeNative]::ReplaceText($body, 'value')
    [MdiSmokeNative]::Send($form, 0x28, $body.ToInt64(), 1) | Out-Null
    [MdiSmokeNative]::Send($body, 2160, 0, 0) | Out-Null # SCI_SETSEL, after dialog focus selects the text.
    [MdiSmokeNative]::Key(9)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue" -and [MdiSmokeNative]::Focus($Main) -eq $body) 'Tab inserts a literal tab and keeps body focus'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null # SCI_UNDO
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'value') 'Tab insertion can be undone'
    [MdiSmokeNative]::ReplaceText($body, "`tvalue`r`n  next")
    [MdiSmokeNative]::Send($body, 2160, 4, 4) | Out-Null
    [MdiSmokeNative]::Key(9, 0x10)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "value`r`n  next" -and [MdiSmokeNative]::Focus($Main) -eq $body) 'Shift+Tab outdents the current line even with the caret inside text'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`n  next") 'Outdent can be undone'
    [MdiSmokeNative]::Send($body, 2160, 10, 10) | Out-Null
    [MdiSmokeNative]::Key(9, 0x10)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`nnext") 'Shift+Tab also removes one indentation width of spaces'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $second.ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $first.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`nnext" -and [MdiSmokeNative]::Text($child).Contains('*')) 'Indentation edits persist in the request and mark the collection changed'
    [MdiSmokeNative]::Key(0x75)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::Focus($Main) -eq [MdiSmokeNative]::Control($child, 1008)) 'F6 leaves the body for the response pane'
}
