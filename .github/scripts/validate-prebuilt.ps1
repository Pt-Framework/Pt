param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$Id,
    [Parameter(Mandatory)][string]$Version,
    [string[]]$Packages = @('zlib', 'libpng', 'libjpeg', 'freetype', 'openssl'),
    [string[]]$ManifestPackages = @()
)

# Smoke test of a prebuilt bundle: unpacks it like jam does after a download
# and lets jam configure resolve the dependencies from it without fetching.

$ErrorActionPreference = 'Stop'
$root = Join-Path (Join-Path (Get-Location) 'prebuilt') $Id
$config = "test-$Id"

Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $root | Out-Null
tar -xzf $Archive -C $root
if ($LASTEXITCODE -ne 0) { throw "Cannot extract $Archive" }

$hash = (Get-FileHash -Algorithm SHA256 $Archive).Hash.ToLower()
[IO.File]::WriteAllText((Join-Path (Join-Path $root 'meta') 'sha256'), "$hash`n")

foreach ($file in @('prebuilt.jam', 'meta/format', 'meta/id', 'meta/version')) {
    if (-not (Test-Path (Join-Path $root $file))) { throw "Bundle misses $file" }
}
if ((Get-Content (Join-Path $root 'meta/version') -Raw).Trim() -ne $Version) {
    throw "meta/version differs from $Version"
}

$manifest = Get-Content (Join-Path $root 'prebuilt.jam') -Raw
foreach ($package in $ManifestPackages) {
    if ($manifest -notmatch "(?m)^prebuilt\.$([regex]::Escape($package))\.VERSION ") {
        throw "prebuilt.jam does not describe $package"
    }
    $cps = Join-Path $root "$package/cps/$package.cps"
    if (-not (Test-Path $cps)) { throw "Missing CPS document $cps" }
    $document = Get-Content $cps -Raw | ConvertFrom-Json
    if ($document.name -ne $package) { throw "CPS name of $package is $($document.name)" }
}

$arguments = @('configure', "-sCONFIG=$config", "--with-prebuilt=$Id",
               "-sPREBUILT_RELEASE=$Version", '--stdc++=20', '--with-openssl')
if ($Id.EndsWith('-mdd')) { $arguments += '--debug' } else { $arguments += @('--optimize', '--debug-info') }

$jam = if ($IsWindows -or $env:OS -eq 'Windows_NT') { '.\jam.bat' } else { './jam.sh' }
& $jam @arguments
if ($LASTEXITCODE -ne 0) { throw "jam configure failed with $LASTEXITCODE" }

# A package that is not found in the bundle would be built inline instead.
$rules = Get-Content (Join-Path (Get-Location) "Jamrules.$config")
foreach ($package in $Packages) {
    $pattern = "^$([regex]::Escape($package))(\.[A-Za-z0-9_+-]+)?\.LOCATION \?= "
    $match = $rules | Where-Object { $_ -match $pattern -and $_ -match 'prebuilt' }
    if (-not $match) { throw "Package $package was not taken from the prebuilt bundle" }
}

# A consumer loads a macOS library by its install name. Jam copies only the
# LOCATION file, so that file has to carry the install name.
if ($IsMacOS) {
    foreach ($line in ($rules | Where-Object { $_ -match '\.LOCATION \?= "(.+\.dylib)" ;' })) {
        $null = $line -match '\.LOCATION \?= "(.+\.dylib)" ;'
        $file = $Matches[1].Replace('\\', '/')
        $output = otool -D $file
        if ($LASTEXITCODE -ne 0) { throw "otool failed for $file" }
        $installName = ($output | Select-Object -Last 1).Trim()
        if ((Split-Path -Leaf $installName) -ne (Split-Path -Leaf $file)) {
            throw "Install name $installName of $file differs from the file name"
        }
    }
}
