function Assert-JetCookedClosure([string]$Directory){
    $root=[IO.Path]::GetFullPath($Directory).TrimEnd('\','/')
    $manifest=Get-Content -LiteralPath (Join-Path $root 'manifest.json') -Raw|ConvertFrom-Json
    if($manifest.SchemaVersion -notin @(1,2) -or @($manifest.Assets).Count -gt 16384 -or @($manifest.Shaders).Count -gt 2){throw '[Cooked.Closure] selected catalog/schema limit.'}
    $levelRoot=$manifest.SchemaVersion -eq 2
    $properties=@($manifest.PSObject.Properties.Name)
    if($levelRoot){
        if('WorldRoots' -in $properties -or 'StartupWorld' -in $properties -or 'LevelRoots' -notin $properties -or 'StartupLevel' -notin $properties -or !$manifest.StartupLevel){throw '[Cooked.Closure] schema 2 requires only explicit Level roots/startup.'}
        $roots=@($manifest.LevelRoots);$startup=$manifest.StartupLevel;$rootKind=5
    }else{
        if('LevelRoots' -in $properties -or 'StartupLevel' -in $properties){throw '[Cooked.Closure] schema 1 cannot contain Level-root fields.'}
        $roots=if('WorldRoots' -in $properties){@($manifest.WorldRoots)}else{@()};$startup=$manifest.StartupWorld;$rootKind=4
    }
    $ids=@{};$paths=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach($asset in $manifest.Assets){
        if($asset.Id -cnotmatch '^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$' -or $ids.ContainsKey($asset.Id) -or !$paths.Add([string]$asset.Path)){throw '[Cooked.Closure] duplicate ID or case-colliding package path.'}
        if($asset.Path -notmatch '^[A-Za-z0-9_./-]+\.jec$' -or $asset.Path -match '(?:^|/)\.\.?(/|$)|^/|//' -or $asset.Key -cnotmatch '^[0-9a-f]{64}$' -or $asset.Digest -cnotmatch '^[0-9a-f]{64}$' -or $asset.Kind -lt 1 -or $asset.Kind -gt 7){throw '[Cooked.Closure] invalid portable catalog record.'}
        $path=[IO.Path]::GetFullPath((Join-Path $root $asset.Path))
        if(!$path.StartsWith($root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath $path -PathType Leaf)){throw '[Cooked.Closure] missing packaged asset.'}
        if((Get-Item -LiteralPath $path).Length -ne [uint64]$asset.ByteSize -or (Get-FileHash -LiteralPath $path).Hash.ToLowerInvariant() -cne $asset.Digest){throw '[Cooked.Closure] stale asset size/digest.'}
        $ids[$asset.Id]=$asset
    }
    foreach($asset in $manifest.Assets){foreach($dependency in @($asset.Dependencies)){if(!$ids.ContainsKey([string]$dependency)){throw '[Cooked.Closure] missing declared dependency.'}}}
    foreach($identity in $roots){if(!$ids.ContainsKey([string]$identity) -or $ids[[string]$identity].Kind -ne $rootKind){throw '[Cooked.Closure] missing declared root or wrong root kind.'}}
    if($startup -and ($startup -notin $roots)){throw '[Cooked.Closure] startup is not a package root.'}
    $shaderKeys=@{}
    foreach($shader in $manifest.Shaders){if($shaderKeys.ContainsKey($shader.Key) -or $shader.Key -cnotmatch '^[0-9a-f]{64}$' -or $shader.Variant -notin @(1,2) -or $shader.LayoutVersion -ne 1){throw '[Cooked.Closure] duplicate/invalid shader recipe.'};$shaderKeys[$shader.Key]=$true}
    if('materialPackages' -in $properties){
        $pkgList=@($manifest.materialPackages)
        if($pkgList.Count -gt 16){throw '[Cooked.Closure] materialPackages cap exceeded.'}
        $pkgKeys=@{};$pkgPaths=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        foreach($pkg in $pkgList){
            if($null -eq $pkg){throw '[Cooked.Closure] null materialPackage entry.'}
            $key=[string]$pkg.key;$digest=[string]$pkg.digest;$rel=[string]$pkg.path
            if($key -cnotmatch '^[0-9a-f]{64}$' -or $key -ceq ('0'*64) -or $pkgKeys.ContainsKey($key)){throw '[Cooked.Closure] duplicate/invalid materialPackage key.'}
            if($digest -cnotmatch '^[0-9a-f]{64}$' -or $digest -ceq ('0'*64)){throw '[Cooked.Closure] invalid materialPackage digest.'}
            if([uint64]$pkg.byteSize -eq 0 -or [uint32]$pkg.materialVariant -eq 0 -or [uint32]$pkg.layoutVersion -eq 0){throw '[Cooked.Closure] invalid materialPackage size/variant/layout.'}
            if($rel -cmatch '(?:^|/)\.\.?(/|$)|^/|//|\\|:' -or $rel -cnotmatch '^Materials/[A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*\.(?:filamat|jetshd)$' -or !$pkgPaths.Add($rel)){throw '[Cooked.Closure] invalid/colliding materialPackage path.'}
            $pkgPath=[IO.Path]::GetFullPath((Join-Path $root $rel))
            if(!$pkgPath.StartsWith($root+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath $pkgPath -PathType Leaf)){throw '[Cooked.Closure] missing packaged material file.'}
            if((Get-Item -LiteralPath $pkgPath).Length -ne [uint64]$pkg.byteSize -or (Get-FileHash -LiteralPath $pkgPath -Algorithm SHA256).Hash.ToLowerInvariant() -cne $digest){throw '[Cooked.Closure] stale materialPackage size/digest.'}
            $pkgKeys[$key]=$true
        }
    }
    return $manifest
}
