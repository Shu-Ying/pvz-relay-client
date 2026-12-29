# Run from an x64 MSVC developer shell after building the Windows Release client.
# Use the same objects and static libraries as the game, replacing only main.obj.
$ErrorActionPreference = 'Stop'
$replica = Join-Path $PSScriptRoot '../src/Lawn/System/RelaySyncReplicaV2.cpp'
if (Select-String -LiteralPath $replica -Pattern 'DrawLineAA|DrawLine|FillRect|DrawRect' -Quiet) {
    throw 'Replica rendering must use shared native graphics.'
}
Push-Location (Join-Path $PSScriptRoot '..\..\build\windows')
try {
    $linkLog = 'pvz-portable.dir\Release\pvz-portable.tlog\link.command.1.tlog'
    $objects = Get-Content -LiteralPath $linkLog -Encoding Unicode | Where-Object {
        $_ -match '^"(?:.+\\)?PVZ-PORTABLE(?:-OBJS)?\.DIR\\RELEASE\\.+\.OBJ"$' -and $_ -notmatch '\\MAIN\.OBJ'
    }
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
    $source = Join-Path $PSScriptRoot 'RelaySyncV2Tests.cpp'
    cl.exe @flags /Zs $source
    if ($LASTEXITCODE) { throw 'Regression test syntax check failed.' }
    cl.exe @flags /O2 /GL /c /FoRelaySyncV2Tests.obj $source
    if ($LASTEXITCODE) { throw 'Regression test compilation failed.' }
    $arguments = @('/NOLOGO /LTCG /OPT:REF /SUBSYSTEM:CONSOLE /OUT:RelaySyncV2Tests.exe RelaySyncV2Tests.obj')
    Set-Content -LiteralPath 'RelaySyncV2Tests.rsp' -Value ($arguments + $objects + $libs.Split(';')) -Encoding ascii
    link.exe '@RelaySyncV2Tests.rsp'
    if ($LASTEXITCODE) { throw 'Regression test link failed.' }
    cargo +stable build --locked --manifest-path ..\..\server\Cargo.toml --target-dir ..\..\server\target --example gift_refund
    if ($LASTEXITCODE) { throw 'Gift refund peer build failed.' }
    $previousCoinClient = $env:PVZ_RUN_COIN_CLIENT
    try {
        $env:PVZ_RUN_COIN_CLIENT = '1'
        cargo +stable test --locked --manifest-path ..\..\server\Cargo.toml --lib -- waiting_coin_client_round_trip --nocapture
        if ($LASTEXITCODE) { throw 'Coin settlement client/server regression failed.' }
    } finally {
        $env:PVZ_RUN_COIN_CLIENT = $previousCoinClient
    }
    .\RelaySyncV2Tests.exe
    if ($LASTEXITCODE) { throw 'Regression tests failed.' }
} finally {
    Pop-Location
}
