@{
    # Each mutation is applied to a fresh repo-shaped copy, then the actual
    # production resolver/checker is executed in a child PowerShell process.
    Valid = @('complete graph')
    Invalid = @('private relative include','undeclared new module edge','cycle',
        'empty graph','missing module','missing native target','unknown capability',
        'unbuilt source','unlisted new module','unsupported include form','missing compiler extraction')
}
