# Shared source-only checks. This is not a resolver or a runtime manager seat.
function Get-JetAmbientLevelManagerViolations([string]$Content){
    if($Content -notmatch '\b(?:PlayLevelManager|GetLevelManager)\b'){return @()}
    $code=[regex]::Replace($Content,'(?s)/\*.*?\*/|//[^\r\n]*|"(?:\\.|[^"\\])*"|''(?:\\.|[^''\\])*''',{
        param($match)
        if($match.Value.StartsWith('/')){return [regex]::Replace($match.Value,'[^\r\n]',' ')}
        return '""'
    })
    $violations=[Collections.Generic.List[string]]::new()
    $type='(?:(?:JetEngine::)?GameFramework::)?PlayLevelManager'
    if($code -match ('\b(?:static|thread_local)\s+(?:(?:inline|const)\s+)*'+$type+'\s*(?:[&*]\s*)?[A-Za-z_]\w*\s*(?=[;={])') -or
       $code -match '\b(?:static|thread_local)\s+(?:const\s+)?auto\s+[A-Za-z_]\w*\s*=[^;{}]*\bGetLevelManager\s*\('){
        $violations.Add('Static/thread-local Level manager authority is forbidden.')
    }
    # Distinguish namespace storage from local values and nonstatic fields.
    # Harmless scalar constants and local invocation-bound values remain valid.
    $declaration='(?m)(?:^|(?<=[;{}]))\s*(?:(?:inline|const)\s+)*'+$type+'\s+(?<Storage>[A-Za-z_]\w*)\s*(?=[;={])'
    $scopes=[Collections.Generic.Stack[bool]]::new();$bodyDepth=0;$boundary=0
    foreach($token in [regex]::Matches($code,$declaration+'|[{};]')){
        if($token.Groups['Storage'].Success){if($bodyDepth -eq 0){$violations.Add('Namespace Level manager storage is forbidden: '+$token.Groups['Storage'].Value)};continue}
        if($token.Value -eq '{'){
            $prefix=$code.Substring($boundary,$token.Index-$boundary)
            $body=$prefix -notmatch '(?m)(?:^|\r?\n)\s*(?:inline\s+)?namespace(?:\s+[A-Za-z_][\w:]*)?\s*$'
            $scopes.Push($body);if($body){++$bodyDepth}
        }elseif($token.Value -eq '}' -and $scopes.Count){if($scopes.Pop()){--$bodyDepth}}
        $boundary=$token.Index+$token.Length
    }
    return @($violations|Select-Object -Unique)
}
