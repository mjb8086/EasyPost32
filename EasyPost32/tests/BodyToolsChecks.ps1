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
    [MdiSmokeNative]::Key($Main, 9)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue" -and [MdiSmokeNative]::Focus($Main) -eq $body) 'Tab inserts a literal tab and keeps body focus'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null # SCI_UNDO
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'value') 'Tab insertion can be undone'
    [MdiSmokeNative]::ReplaceText($body, "`tvalue`r`n  next")
    [MdiSmokeNative]::Send($body, 2160, 4, 4) | Out-Null
    [MdiSmokeNative]::Key($Main, 9, 0x10)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "value`r`n  next" -and [MdiSmokeNative]::Focus($Main) -eq $body) 'Shift+Tab outdents the current line even with the caret inside text'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`n  next") 'Outdent can be undone'
    [MdiSmokeNative]::Send($body, 2160, 10, 10) | Out-Null
    [MdiSmokeNative]::Key($Main, 9, 0x10)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`nnext") 'Shift+Tab also removes one indentation width of spaces'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $second.ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $first.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq "`tvalue`r`nnext" -and [MdiSmokeNative]::Text($child).Contains('*')) 'Indentation edits persist in the request and mark the collection changed'
    [MdiSmokeNative]::Key($Main, 0x75)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::Focus($Main) -eq [MdiSmokeNative]::Control($child, 1008)) 'F6 leaves the body for the response pane'

    $goToLine = [MdiSmokeNative]::Control($child, 1232)
    $goToButton = [MdiSmokeNative]::Control($child, 1233)
    Assert-Check ([MdiSmokeNative]::CueText($goToLine) -ceq 'go to') 'The line-number field has a go to placeholder'
    Assert-Check ([MdiSmokeNative]::Bounds($goToLine).Right -lt [MdiSmokeNative]::Bounds($goToButton).Left) 'The line-number field is immediately left of Go to'
    $lines = "alpha`r`n" + [char]0x3B2 + "eta`r`nthird`r`n"
    [MdiSmokeNative]::ReplaceText($body, $lines)
    [MdiSmokeNative]::Send($form, 0x28, $goToLine.ToInt64(), 1) | Out-Null
    [MdiSmokeNative]::ReplaceText($goToLine, '2')
    [MdiSmokeNative]::Key($Main, 13)
    Start-Sleep -Milliseconds 150
    Assert-Check ([MdiSmokeNative]::Send($body, 2008, 0, 0).ToInt64() -eq 7 -and [MdiSmokeNative]::Focus($Main) -eq $body) 'Enter jumps to the start of the requested one-based line and focuses the body'
    [MdiSmokeNative]::ReplaceText($goToLine, '4')
    [MdiSmokeNative]::Send($goToButton, 0xF5, 0, 0) | Out-Null
    $lastPosition = [Text.Encoding]::UTF8.GetByteCount($lines)
    Assert-Check ([MdiSmokeNative]::Send($body, 2008, 0, 0).ToInt64() -eq $lastPosition) 'Go to reaches the final empty line after a trailing newline'
    foreach ($invalid in @('0', '5', '99999999999999999999', '-1', '2x', '')) {
        [MdiSmokeNative]::Send($form, 0x28, $goToLine.ToInt64(), 1) | Out-Null
        [MdiSmokeNative]::ReplaceText($goToLine, $invalid)
        [MdiSmokeNative]::Key($Main, 13)
        Start-Sleep -Milliseconds 75
        Assert-Check ([MdiSmokeNative]::Send($body, 2008, 0, 0).ToInt64() -eq $lastPosition -and [MdiSmokeNative]::Focus($Main) -eq $goToLine) "Invalid line number '$invalid' keeps the caret and allows correction"
    }
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $lines) 'Go to and invalid input preserve all body text exactly'
    [MdiSmokeNative]::ReplaceText($body, '')
    [MdiSmokeNative]::ReplaceText($goToLine, '1')
    [MdiSmokeNative]::Send($goToButton, 0xF5, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Focus($Main) -eq $body -and [MdiSmokeNative]::Send($body, 2008, 0, 0).ToInt64() -eq 0) 'Line one is valid in an empty body'

    [MdiSmokeNative]::Send($client, 0x223, $child.ToInt64(), 0) | Out-Null # WM_MDIRESTORE
    [MdiSmokeNative]::MoveWindow($child, 10, 10, 640, 600, $true) | Out-Null
    $contentType = [MdiSmokeNative]::Control($child, 1010)
    Assert-Check ([MdiSmokeNative]::Bounds($goToLine).Top -gt [MdiSmokeNative]::Bounds($contentType).Top -and [MdiSmokeNative]::Bounds($body).Top -ge [MdiSmokeNative]::Bounds($goToButton).Bottom) 'At narrow widths the tools wrap to a second row above the body'
    [MdiSmokeNative]::Send($client, 0x225, $child.ToInt64(), 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Bounds($goToLine).Top -eq [MdiSmokeNative]::Bounds($contentType).Top) 'At wider widths the body tools fit on one row'

    $findButton = [MdiSmokeNative]::Control($child, 1231)
    $formatButton = [MdiSmokeNative]::Control($child, 1011)
    Assert-Check ([MdiSmokeNative]::Bounds($findButton).Right -lt [MdiSmokeNative]::Bounds($formatButton).Left) 'Find/Replace sits immediately left of Format JSON'
    [MdiSmokeNative]::ReplaceText($body, 'cat scatter CAT cat')
    [MdiSmokeNative]::Send($form, 0x28, $body.ToInt64(), 1) | Out-Null
    [MdiSmokeNative]::Send($body, 2160, 0, 0) | Out-Null
    [MdiSmokeNative]::Key($Main, 0x46, 0x11) # Ctrl+F
    Start-Sleep -Milliseconds 200
    $dialog = [MdiSmokeNative]::Dialog($app.Id)
    Assert-Check ($dialog -ne [IntPtr]::Zero -and [MdiSmokeNative]::Control($dialog, 1153) -ne [IntPtr]::Zero) 'Ctrl+F opens the native modeless Find/Replace dialog'
    $findText = [MdiSmokeNative]::Control($dialog, 1152)
    $replaceText = [MdiSmokeNative]::Control($dialog, 1153)
    [MdiSmokeNative]::ReplaceText($findText, 'cat')
    [MdiSmokeNative]::ReplaceText($replaceText, 'dog')
    [MdiSmokeNative]::Send($dialog, 0x111, 1, 0) | Out-Null # Find Next
    Assert-Check ([MdiSmokeNative]::Send($body, 2143, 0, 0).ToInt64() -eq 0 -and [MdiSmokeNative]::Send($body, 2145, 0, 0).ToInt64() -eq 3) 'Find Next selects a match without modifying the body'
    [MdiSmokeNative]::Send($dialog, 0x111, 1024, 0) | Out-Null # Replace
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'dog scatter CAT cat') 'Replace changes the selected match'
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($dialog, 1040), 0xF1, 1, 0) | Out-Null # Whole word
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($dialog, 1041), 0xF1, 1, 0) | Out-Null # Match case
    [MdiSmokeNative]::Send($body, 2160, 0, 0) | Out-Null
    [MdiSmokeNative]::Send($dialog, 0x111, 1, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($body, 2143, 0, 0).ToInt64() -eq 16) 'Whole-word and case options skip substrings and different case'
    [MdiSmokeNative]::Send($dialog, 0x111, 1, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::Send($body, 2143, 0, 0).ToInt64() -eq 16) 'Find Next wraps back to the only matching occurrence'
    [MdiSmokeNative]::Send($body, 2160, 0, 3) | Out-Null # Select unrelated text.
    [MdiSmokeNative]::Send($dialog, 0x111, 1024, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'dog scatter CAT cat') 'Replace finds next instead of overwriting an unrelated selection'
    [MdiSmokeNative]::Send([MdiSmokeNative]::Control($dialog, 1041), 0xF1, 0, 0) | Out-Null
    [MdiSmokeNative]::ReplaceText($replaceText, 'catcat')
    [MdiSmokeNative]::Send($dialog, 0x111, 1025, 0) | Out-Null # Replace All
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'dog scatter catcat catcat') 'Replace All respects whole words and does not reprocess replacement text'
    [MdiSmokeNative]::Send($body, 2176, 0, 0) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq 'dog scatter CAT cat') 'One undo restores every Replace All change'
    $unicode = 'caf' + [char]0xE9
    [MdiSmokeNative]::ReplaceText($body, "$unicode $unicode")
    [MdiSmokeNative]::ReplaceText($findText, $unicode)
    [MdiSmokeNative]::ReplaceText($replaceText, ([char]0x65E5).ToString())
    [MdiSmokeNative]::Send($dialog, 0x111, 1025, 0) | Out-Null
    $expectedUnicode = ([char]0x65E5).ToString() + ' ' + [char]0x65E5
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $expectedUnicode) 'Find/Replace handles Unicode with different UTF-8 byte lengths'
    [MdiSmokeNative]::Send($dialog, 0x111, 2, 0) | Out-Null
    Assert-Check (-not [MdiSmokeNative]::IsWindow($dialog)) 'The modeless Find/Replace dialog closes normally'
    [MdiSmokeNative]::Send($findButton, 0xF5, 0, 0) | Out-Null # BM_CLICK
    $dialog = [MdiSmokeNative]::Dialog($app.Id)
    Assert-Check ($dialog -ne [IntPtr]::Zero -and [MdiSmokeNative]::ControlText([MdiSmokeNative]::Control($dialog, 1152)) -ceq $unicode) 'The Find/Replace button reopens the dialog with the previous search'
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $second.ToInt64()) | Out-Null
    [MdiSmokeNative]::Send($tree, 0x110B, 9, $first.ToInt64()) | Out-Null
    Assert-Check ([MdiSmokeNative]::ControlText($body) -ceq $expectedUnicode) 'Replacement edits persist across request selection changes'
    # Leave the modeless dialog open: closing the owning collection must destroy it.
    Invoke-CommandId 0xE102
    Assert-Check (-not [MdiSmokeNative]::IsWindow($dialog)) 'Closing the collection also destroys its Find/Replace dialog'
}
