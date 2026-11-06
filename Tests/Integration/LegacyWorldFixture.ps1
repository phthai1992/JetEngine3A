function Set-LegacyWorldFixture([string]$ProjectRoot){
    $full=[IO.Path]::GetFullPath($ProjectRoot)
    if($full.Replace('\','/') -notmatch '/(Saved|Intermediate|DerivedData)/'){throw '[Legacy.Fixture] only ignored copied project trees may be rewritten.'}
    $path=Join-Path $full 'Project.psd1';$body=[IO.File]::ReadAllText($path)
    $body=[regex]::Replace($body,'(?i)SchemaVersion\s*=\s*3','SchemaVersion=2')
    $body=[regex]::Replace($body,'(?i)Additional(?:World|Level)Roots\s*=\s*@\([^)]*\)',"AdditionalWorldRoots=@('Content/Worlds/Alternate.jetworld','Content/Worlds/Resources.jetworld')")
    if($body -notmatch 'AdditionalWorldRoots'){throw '[Legacy.Fixture] explicit old root list required.'}
    [IO.File]::WriteAllText($path,$body)
    [IO.File]::WriteAllText((Join-Path $full 'Config/DefaultEngine.ini'),"[Worlds]`nGameDefaultWorld=Content/Worlds/Default.jetworld`nEditorStartupWorld=Content/Worlds/Default.jetworld`n")
}
