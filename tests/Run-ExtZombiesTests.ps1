# Run from an x64 MSVC developer shell after building the Windows Release client.
# Uses the same compiled objects and static libraries as the game, replacing only main.obj.
$ErrorActionPreference = 'Stop'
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
    $outDir = 'Release\tests'
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
    $objPath = Join-Path $outDir 'ExtZombiesTests.obj'
    $rspPath = Join-Path $outDir 'ExtZombiesTests.rsp'
    $exePath = Join-Path $outDir 'ExtZombiesTests.exe'
    $source = Join-Path $PSScriptRoot 'ExtZombiesTests.cpp'
    cl.exe @flags /Zs $source
    if ($LASTEXITCODE) { throw 'ExtZombiesTests syntax check failed.' }
    cl.exe @flags /O2 /GL /c "/Fo:$objPath" $source
    if ($LASTEXITCODE) { throw 'ExtZombiesTests compilation failed.' }
    $arguments = @("/NOLOGO /LTCG /OPT:REF /SUBSYSTEM:CONSOLE /OUT:$exePath $objPath")
    Set-Content -LiteralPath $rspPath -Value ($arguments + $objects + $libs.Split(';')) -Encoding ascii
    link.exe "@$rspPath"
    if ($LASTEXITCODE) { throw 'ExtZombiesTests link failed.' }
    & ".\$exePath"
    if ($LASTEXITCODE) { throw 'ExtZombiesTests failed.' }
} finally {
    Pop-Location
}
