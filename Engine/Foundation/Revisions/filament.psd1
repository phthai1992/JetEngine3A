@{
    SchemaVersion = 1
    RepositoryUrl = 'https://github.com/google/filament.git'
    Tag = 'v1.81.0'
    Commit = '22c5385ad79d62893d2c49b8fa9b2c0f9112b1cc'
    ExpectedNdkRevision = '27.0.12077973'
    MinCMakeVersion = '3.22.1'
    CMakeFlags = @(
        '-DFILAMENT_SUPPORTS_VULKAN=ON'
        '-DFILAMENT_SUPPORTS_OPENGL=OFF'
        '-DFILAMENT_SUPPORTS_METAL=OFF'
        '-DFILAMENT_SUPPORTS_WEBGPU=OFF'
        '-DFILAMENT_SKIP_SAMPLES=ON'
        '-DFILAMENT_ENABLE_JAVA=OFF'
    )
    Windows = @{
        Abi = 'x64'
        CrtByConfiguration = @{
            Debug = 'MDd'
            Release = 'MD'
        }
        ExtraCMakeFlags = @(
            '-DUSE_STATIC_CRT=OFF'
            '-DFILAMENT_SKIP_SDL2=ON'
        )
        HostTools = @(
            'matc.exe'
            'cmgen.exe'
        )
        StaticLibraries = @(
            'filament.lib'
            'backend.lib'
            'bluevk.lib'
            'filabridge.lib'
            'filaflat.lib'
            'utils.lib'
            'geometry.lib'
            'smol-v.lib'
            'ibl.lib'
            'zstd.lib'
        )
    }
    Android = @{
        Abi = 'arm64-v8a'
        ApiLevel = 31
        Stl = 'c++_shared'
        ExtraCMakeFlags = @(
            '-DFILAMENT_SKIP_SDL2=ON'
        )
        StaticLibraries = @(
            'libfilament.a'
            'libbackend.a'
            'libbluevk.a'
            'libfilabridge.a'
            'libfilaflat.a'
            'libutils.a'
            'libgeometry.a'
            'libsmol-v.a'
            'libibl.a'
            'libzstd.a'
        )
    }
}
