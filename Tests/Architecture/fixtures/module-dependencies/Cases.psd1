@{
    # Each mutation is applied to a fresh repo-shaped copy, then the actual
    # production resolver/checker is executed in a child PowerShell process.
    Valid = @('complete graph','owning test header','public per-source root','checked level manager')
    Invalid = @('private relative include','undeclared new module edge','cycle',
        'empty graph','missing module','missing native target','unknown capability',
        'unbuilt source','unlisted new module','unsupported include form','missing compiler extraction','shipping test header use',
        'private per-source root','uncompiled source roots','missing managed header','missing managed factory',
        'ambient level manager','static level manager','manager public private include','manager private per-source root')
}
