function Get-ContentBudgetEvidence([string]$Text,[ValidateSet('Windows','Android')][string]$Platform,[string]$ProfileHash){
    $limits=if($Platform -eq 'Windows'){@{Cpu=256MB;Gpu=256MB;Retiring=64MB;Upload=8MB}}else{@{Cpu=96MB;Gpu=128MB;Retiring=32MB;Upload=4MB}}
    $samples=@()
    foreach($match in [regex]::Matches($Text,'JetEngineResources profile=([A-Fa-f0-9]{64});([^\r\n]+)')){
        if($match.Groups[1].Value -cne $ProfileHash){throw '[Content.Budget] Profile hash mismatch.'}
        $sample=@{};foreach($field in $match.Groups[2].Value.Split(';')){if($field -match '^([A-Za-z]+)=(\d+)$'){[uint64]$number=0;if(![uint64]::TryParse($Matches[2],[ref]$number)){throw '[Content.Budget] Counter overflow.'};$sample[$Matches[1]]=$number}}
        foreach($field in @('cpuAllocated','gpuAllocated','gpuResident','gpuUploading','gpuRetiring','gpuPeak','uploadFrame','pendingUploads','demands','cacheHits','cpuAssetPeak','cpuIoPeak','cpuUploadPeak','gpuRetiringPeak','submitted','completed','ioPending','ioPeak','assetPending')){if(!$sample.ContainsKey($field)){throw "[Content.Budget] Missing $field"}}
        if($sample.cpuAllocated -gt $limits.Cpu -or $sample.gpuAllocated -gt $limits.Gpu -or $sample.gpuPeak -gt $limits.Gpu -or $sample.gpuRetiring -gt $limits.Retiring -or $sample.uploadFrame -gt $limits.Upload -or $sample.demands -gt 1024){throw '[Content.Budget] Profile cap exceeded.'}
        foreach($field in @('gpuResident','gpuUploading','gpuRetiring')){if($sample[$field] -gt $sample.gpuAllocated){throw '[Content.Budget] GPU state must be a subset of allocated storage.'}}
        $ioLimit=if($Platform -eq 'Windows'){8MB}else{4MB};$copyLimit=if($Platform -eq 'Windows'){64MB}else{16MB};$ioCount=if($Platform -eq 'Windows'){128}else{64}
        if($sample.cpuAssetPeak -gt $limits.Cpu -or $sample.cpuIoPeak -gt $ioLimit -or $sample.cpuUploadPeak -gt $copyLimit -or $sample.gpuRetiringPeak -gt $limits.Retiring -or $sample.completed -gt $sample.submitted -or $sample.ioPeak -gt $ioCount -or $sample.ioPending -gt $sample.ioPeak -or $sample.assetPending -gt 64){throw '[Content.Budget] Peak, queue or completion invariant failed.'}
        $samples+=$sample
    }
    if(!$samples.Count){throw '[Content.Budget] No actual native resource samples.'}
    return @{Status='Passed';Platform=$Platform;ProfileHash=$ProfileHash;Limits=$limits;Samples=$samples}
}
