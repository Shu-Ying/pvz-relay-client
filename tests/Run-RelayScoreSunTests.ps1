# Run in an x64 MSVC developer shell after building the Windows Release client.
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..\..\build\windows')
try {
    $objects = Get-Content -LiteralPath 'pvz-portable.dir\Release\pvz-portable.tlog\link.command.1.tlog' -Encoding Unicode |
        Where-Object { $_ -match '^"(?:.+\\)?PVZ-PORTABLE(?:-OBJS)?\.DIR\\RELEASE\\.+\.OBJ"$' -and $_ -notmatch '\\MAIN\.OBJ' }
    [xml]$project = Get-Content -LiteralPath 'pvz-portable.vcxproj' -Raw
    $release = $project.Project.ItemDefinitionGroup | Where-Object { $_.Condition -like "*'Release|x64'*" }
    $libs = $release.Link.AdditionalDependencies
    if (!$objects -or !$libs) { throw 'Build the x64 Release client first.' }

    $vcpkgInstalled = 'vcpkg_installed'
    if (Test-Path -LiteralPath 'CMakeCache.txt' -PathType Leaf) {
        $vcpkgHit = Select-String -LiteralPath 'CMakeCache.txt' -Pattern '^VCPKG_INSTALLED_DIR:PATH=(.+)$' | Select-Object -First 1
        if ($vcpkgHit) { $vcpkgInstalled = $vcpkgHit.Matches[0].Groups[1].Value }
    }
    $flags = @('/nologo', '/std:c++20', '/EHsc', '/MT', '/utf-8', '/W1', '/DWIN32', '/D_WINDOWS',
        '/DNDEBUG', '/DWINDOWS', '/DNOMINMAX', '/DPVZ_RELAY_ONLINE=1', '/DPVZ_PERF_PROBE=0',
        '/I../../client/src/SexyAppFramework/platform/default', '/I.', '/I../../client/src',
        '/I../../client/src/SexyAppFramework', "/I$vcpkgInstalled/x64-windows-static/include")
    $source = Join-Path $PSScriptRoot 'RelayScoreSunTests.cpp'
    cl.exe @flags /Zs ../../client/src/Lawn/System/RelayClient.cpp $source
    if ($LASTEXITCODE) { throw 'Score room syntax check failed.' }
    cl.exe @flags /O2 /GL /c /FoRelayScoreSunTests.obj $source
    if ($LASTEXITCODE) { throw 'Score room test compilation failed.' }
    $argsLine = '/NOLOGO /LTCG /OPT:REF /SUBSYSTEM:CONSOLE /OUT:RelayScoreSunTests.exe RelayScoreSunTests.obj'
    Set-Content -LiteralPath 'RelayScoreSunTests.rsp' -Value (@($argsLine) + $objects + $libs.Split(';')) -Encoding ascii
    link.exe '@RelayScoreSunTests.rsp'
    if ($LASTEXITCODE) { throw 'Score room test link failed.' }

    $wire = cargo test --locked --manifest-path ../../server/Cargo.toml --lib score_p4_wire_budgets_and_resume -- --nocapture
    if ($LASTEXITCODE) { throw 'Rust snapshot generation failed.' }
    # Keep rejected-line diagnostics separate from real player logs.
    $dir = New-Item -ItemType Directory -Path ("score-sun-" + [guid]::NewGuid().ToString('N'))
    Set-Location -LiteralPath $dir.FullName
    $wire | ..\RelayScoreSunTests.exe
    if ($LASTEXITCODE) { throw 'Score room regression failed.' }
} finally {
    Pop-Location
}
