param([string] $ReleaseTag)

$ErrorActionPreference = 'Stop'
$modDirectory = Join-Path $PSScriptRoot 'stick_circles'
$manifest = Get-Content -LiteralPath (Join-Path $modDirectory 'mod.toml') -Raw
$versionMatch = [regex]::Match($manifest, '(?m)^version\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z.-]+)?)"\s*$')
if (-not $versionMatch.Success) {
    throw 'Expected a version in stick_circles/mod.toml.'
}
$version = $versionMatch.Groups[1].Value
if ($ReleaseTag -and $ReleaseTag -cne "v$version") {
    throw "Release tag '$ReleaseTag' does not match manifest version 'v$version'."
}

$files = @(
    'mod.toml'
    'stick_circles.dll'
    'LICENSE'
    'loader-license.txt'
    'SURVEY-SDK-LICENSE.txt'
    'IMGUI-LICENSE.txt'
)
foreach ($file in $files) {
    if (-not (Test-Path -LiteralPath (Join-Path $modDirectory $file) -PathType Leaf)) {
        throw "Missing $file. Run build_survey.cmd before packaging."
    }
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$outputDirectory = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$zipPath = Join-Path $outputDirectory "Survey-Stick-Circles-$version.zip"
$temporaryZip = Join-Path $outputDirectory ([System.IO.Path]::GetRandomFileName())
try {
    $archive = [System.IO.Compression.ZipFile]::Open($temporaryZip, 'Create')
    try {
        foreach ($file in $files) {
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, (Join-Path $modDirectory $file), "stick_circles/$file"
            ) | Out-Null
        }
    } finally {
        $archive.Dispose()
    }
    Move-Item -LiteralPath $temporaryZip -Destination $zipPath -Force
} finally {
    if (Test-Path -LiteralPath $temporaryZip) {
        Remove-Item -LiteralPath $temporaryZip
    }
}
Write-Output $zipPath
