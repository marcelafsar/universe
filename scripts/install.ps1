param([switch]$CheckRuntime, [switch]$OfferDriver)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path $PSScriptRoot -Parent)
$out = 'build\install'

function Install-MicrosoftPackage($url, $name, $arguments) {
    $temp = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
    $exe = Join-Path $temp.FullName $name
    try {
        Write-Host "Downloading $name from Microsoft..."
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue'
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $exe
        $signature = Get-AuthenticodeSignature -FilePath $exe
        if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(^|, )O=Microsoft Corporation(,|$)') {
            throw "Microsoft signature verification failed for $name."
        }
        $process = Start-Process $exe -ArgumentList $arguments -Verb RunAs -Wait -PassThru
        if ($process.ExitCode -in 3010,1641) { throw 'Restart Windows, then run install.bat again.' }
        if ($process.ExitCode -ne 0) { throw "$name exited with code $($process.ExitCode)." }
    } finally {
        Remove-Item -LiteralPath $exe -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath $temp.FullName -ErrorAction SilentlyContinue
    }
}

if ($CheckRuntime) {
    $runtime = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64' -ErrorAction SilentlyContinue
    $toolset = [version]$env:VCToolsVersion.Trim()
    if ($runtime.Installed -ne 1 -or [version]($runtime.Version.TrimStart('v')) -lt $toolset) {
        Install-MicrosoftPackage 'https://aka.ms/vs/17/release/vc_redist.x64.exe' 'vc_redist.x64.exe' '/install /passive /norestart'
    }
    foreach ($file in 'UniverseAi.exe','onnxruntime.dll','onnxruntime_providers_shared.dll','DirectML.dll',
             'reference-best.onnx','reference-best.fp16.onnx','interception.dll','interception\install-interception.exe','Roboto-Medium.ttf') {
        if (!(Test-Path -LiteralPath "$out\$file" -PathType Leaf)) { throw "Missing $file. Rebuild with a clean build\install folder." }
    }
    Write-Host "Ready: $out\UniverseAi.exe"
    exit 0
}

if ($OfferDriver) {
    if (Test-Path "$env:SystemRoot\System32\drivers\interception.sys") { exit 0 }
    Write-Host 'The default mouse output uses a system-wide Interception driver.'
    Write-Host 'Its bundled installer is unsigned. Skip for preview or another input method.'
    if ((Read-Host 'Install Interception now? [y/N]') -eq 'y') {
        $driver = "$out\interception\install-interception.exe"
        if ((Get-FileHash -LiteralPath $driver).Hash -ne 'E137863A79DA797F08E7A137280FF2A123809044A888FD75CE9C973198915ABE') {
            throw 'Unexpected Interception installer checksum.'
        }
        $process = Start-Process $driver -ArgumentList '/install' -Verb RunAs -Wait -PassThru
        if ($process.ExitCode -notin 0,3010) { throw "Driver setup exited with code $($process.ExitCode)." }
        Write-Host 'Restart Windows before using mouse output. Check status in Setup > Input.'
        Read-Host 'Press Enter to open Universe AI' | Out-Null
    }
    exit 0
}

if (![Environment]::Is64BitProcess -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') { throw 'Run setup on x64 Windows using 64-bit Explorer.' }
foreach ($file in 'CMakeLists.txt','src\input\gamepad_input.cpp','third_party\vigem\src\ViGEmClient.cpp',
         'third_party\keyauth\auth.cpp','third_party\models\best.onnx','refrence\best.fp16.onnx',
         'third_party\onnxruntime-directml\build\native\include\dml_provider_factory.h') {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file. Extract the complete project before installing." }
}

$finder = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
function Test-BuildTools {
    if (!(Test-Path -LiteralPath $finder)) { return $false }
    $vs = & $finder -latest -products '*' -version '[17.0,)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
    $kits = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue).KitsRoot10
    return ($vs -and $kits -and (Test-Path "$kits\Lib\*\um\x64\kernel32.lib"))
}
if (!(Test-BuildTools)) {
    $options = '--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --add Microsoft.VisualStudio.Component.VC.CMake.Project'
    if (Test-Path -LiteralPath $finder) {
        $existing = & $finder -latest -products Microsoft.VisualStudio.Product.BuildTools -version '[18.0,19.0)' -property installationPath
        if ($existing) { $options = 'modify --installPath "' + $existing + '" ' + $options }
    }
    Install-MicrosoftPackage 'https://aka.ms/vs/18/stable/vs_buildtools.exe' 'vs_BuildTools.exe' $options
    if (!(Test-BuildTools)) { throw 'In Visual Studio Installer, add Desktop development with C++, CMake tools and a Windows SDK.' }
}

