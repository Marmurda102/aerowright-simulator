# Builds Aerowright in Release, runs the tests, and makes the download zip:
#   dist\Aerowright-<version>-win64.zip  (+ a .sha256 checksum next to it)
#
# Run from anywhere:
#   powershell -ExecutionPolicy Bypass -File packaging\package.ps1

# Native tools (cmake, ctest) are checked by exit code; cmdlets stop on error explicitly.
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# Version comes from CMakeLists.txt so there's one place to change it.
$cmakeText = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if ($cmakeText -notmatch 'project\(Aerowright\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') { throw 'Version not found in CMakeLists.txt' }
$version = $Matches[1]
if ($cmakeText -match 'AEROWRIGHT_VERSION_SUFFIX\s+"([^"]*)"') { $version += $Matches[1] }  # -rc1 and so on
$documentation = Get-Content (Join-Path $root 'docs\documentation\style.typ') -Raw
if (-not $documentation.Contains("app-version = `"$version`"")) { throw "The documentation is not for version $version (docs\documentation\style.typ)" }
$release = $version -match '^[0-9.]+$'  # not a test version (-rc1)
$pdf = Join-Path $root "$(if ($release) { 'website\downloads' } else { 'build' })\Aerowright-$version-documentation.pdf"
if (-not (Test-Path $pdf)) { throw "The documentation is not built: run tools\make-documentation.py ($pdf)" }
Write-Host "Packaging Aerowright $version"

cmake --preset release
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
cmake --build --preset release
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
ctest --preset release -j 6
if ($LASTEXITCODE -ne 0) { throw 'Tests failed: not packaging' }

$build = Join-Path $root 'build\release'
$dist = Join-Path $root 'dist'
$stageName = 'Aerowright'  # the folder in the zip
$staging = Join-Path $root 'build\package'  # not in dist: an unzipped copy there may hold someone's saves
$stage = Join-Path $staging $stageName
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage, $dist | Out-Null

Copy-Item -ErrorAction Stop (Join-Path $build 'Aerowright.exe') $stage
Copy-Item -ErrorAction Stop -Recurse (Join-Path $root 'shaders') (Join-Path $stage 'shaders')
Copy-Item -ErrorAction Stop (Join-Path $root 'LICENSE') (Join-Path $stage 'LICENSE.txt')
Copy-Item -ErrorAction Stop $pdf (Join-Path $stage 'Aerowright Documentation.pdf')
(Get-Content (Join-Path $root 'packaging\README.txt') -Raw).Replace('{VERSION}', $version) |
    Set-Content -Encoding utf8 (Join-Path $stage 'README.txt')

# Licences of the open-source libraries compiled into the .exe.
$deps = Join-Path $build '_deps'
$licences = @(
    @('GLFW', 'glfw-src\LICENSE.md'),
    @('Dear ImGui', 'imgui-src\LICENSE.txt'),
    @('ImPlot', 'implot-src\LICENSE'),
    @('GLM', 'glm-src\copying.txt'),
    @('stb', 'stb-src\LICENSE'),
    @('nlohmann/json', 'nlohmann_json-src\LICENSE.MIT'),
    @('miniz', 'miniz-src\LICENSE')
)
$out = New-Object System.Text.StringBuilder
[void]$out.AppendLine('Aerowright uses these open-source libraries. Their licences follow.')
[void]$out.AppendLine('')
foreach ($l in $licences) {
    $file = Join-Path $deps $l[1]
    if (-not (Test-Path $file)) { throw "Licence file missing: $file" }
    [void]$out.AppendLine('=' * 78)
    [void]$out.AppendLine($l[0])
    [void]$out.AppendLine('=' * 78)
    [void]$out.AppendLine((Get-Content $file -Raw))
}
[void]$out.AppendLine('=' * 78)
[void]$out.AppendLine('glad (OpenGL loader, generated code)')
[void]$out.AppendLine('=' * 78)
[void]$out.AppendLine('Generated with glad 2 (https://github.com/Dav1dde/glad). Generated files: WTFPL OR CC0-1.0;')
[void]$out.AppendLine('Khronos registry content (khrplatform.h, gl.xml): Apache License 2.0.')
Set-Content -Encoding utf8 -Path (Join-Path $stage 'THIRD_PARTY_LICENSES.txt') -Value $out.ToString()

# Zip it, then write a checksum people can compare after downloading.
$zip = Join-Path $dist "Aerowright-$version-win64.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
# Windows' own tar.exe writes standard zips (forward-slash paths); PowerShell 5.1's
# Compress-Archive writes backslashes, which some unzip tools turn into odd file names.
& "$env:SystemRoot\System32\tar.exe" -a -c -f $zip -C $staging $stageName
if ($LASTEXITCODE -ne 0) { throw 'Zipping failed' }
$hash = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower()
Set-Content -Encoding ascii -Path "$zip.sha256" -Value "$hash  Aerowright-$version-win64.zip"

# A release (no -rc suffix) also goes on the website; older versions stay beside it.
if ($release) {
    $downloads = Join-Path $root 'website\downloads'
    New-Item -ItemType Directory -Force $downloads | Out-Null
    Copy-Item -ErrorAction Stop -Force $zip $downloads
    # The Download and Documentation pages show the newest release and list the older ones.
    $python = Join-Path $root 'build\pyenv\Scripts\python.exe'
    if (Test-Path $python) {
        & $python (Join-Path $root 'tools\website_parts.py') | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'The website pages were not updated' }
    }
}

$sizeMb = [math]::Round((Get-Item $zip).Length / 1MB, 2)
Write-Host ""
Write-Host "Done: $zip ($sizeMb MB)"
Write-Host "SHA-256: $hash"
