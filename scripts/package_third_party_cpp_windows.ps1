param(
    [string]$OutDir = "",
    [string]$BuildDir = "",
    [string]$Config = "Release",
    [string]$Generator = "",
    [string]$Arch = "x64",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

$RootDir = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$CppDir = Join-Path $RootDir "industrial-agent-cpp"

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $CppDir "build-windows"
}
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $RootDir "dist/third_party_cpp_windows_sdk"
}

function New-CleanDirectory {
    param([string]$Path)
    if (Test-Path $Path) {
        Remove-Item $Path -Recurse -Force
    }
    New-Item -ItemType Directory -Path $Path | Out-Null
}

function Copy-FirstExisting {
    param(
        [string[]]$Candidates,
        [string]$DestinationDirectory
    )
    foreach ($candidate in $Candidates) {
        if (Test-Path $candidate) {
            Copy-Item $candidate -Destination $DestinationDirectory -Force
            return (Join-Path $DestinationDirectory (Split-Path $candidate -Leaf))
        }
    }
    throw "None of the expected files exists: $($Candidates -join ', ')"
}

$configureArgs = @(
    "-S", $CppDir,
    "-B", $BuildDir,
    "-DBUILD_WINDOWS_SDK=ON",
    "-DBUILD_TESTS=ON",
    "-DBUILD_API_SERVER=OFF",
    "-DBUILD_DEFECT_CLIENT=ON",
    "-DBUILD_THIRD_PARTY_SIM=ON"
)

if (-not [string]::IsNullOrWhiteSpace($Generator)) {
    $configureArgs += @("-G", $Generator)
    if (-not [string]::IsNullOrWhiteSpace($Arch)) {
        $configureArgs += @("-A", $Arch)
    }
}

& cmake @configureArgs
if ($LASTEXITCODE -ne 0) {
    throw "cmake configure failed with exit code $LASTEXITCODE"
}

& cmake --build $BuildDir --config $Config
if ($LASTEXITCODE -ne 0) {
    throw "cmake build failed with exit code $LASTEXITCODE"
}

if (-not $SkipTests) {
    Push-Location $BuildDir
    try {
        & ctest -C $Config --output-on-failure
        if ($LASTEXITCODE -ne 0) {
            throw "ctest failed with exit code $LASTEXITCODE"
        }
    }
    finally {
        Pop-Location
    }
}

New-CleanDirectory $OutDir

$includeDir = Join-Path $OutDir "include/industrial_agent/c_api"
$binDir = Join-Path $OutDir "bin"
$libDir = Join-Path $OutDir "lib"
$examplesDir = Join-Path $OutDir "examples"
$docsDir = Join-Path $OutDir "docs"
$dataExampleDir = Join-Path $OutDir "data_example"
$dataDir = Join-Path $OutDir "data"
$fixtureDir = Join-Path $OutDir "tests/fixtures/defect_golden"

New-Item -ItemType Directory -Path $includeDir -Force | Out-Null
New-Item -ItemType Directory -Path $binDir -Force | Out-Null
New-Item -ItemType Directory -Path $libDir -Force | Out-Null
New-Item -ItemType Directory -Path $examplesDir -Force | Out-Null
New-Item -ItemType Directory -Path $docsDir -Force | Out-Null
New-Item -ItemType Directory -Path $dataExampleDir -Force | Out-Null
New-Item -ItemType Directory -Path $dataDir -Force | Out-Null
New-Item -ItemType Directory -Path $fixtureDir -Force | Out-Null

Copy-Item (Join-Path $CppDir "include/industrial_agent/c_api/defect_analysis.h") -Destination $includeDir -Force

Copy-FirstExisting @(
    (Join-Path $BuildDir "bin/$Config/industrial_agent_core.dll"),
    (Join-Path $BuildDir "bin/industrial_agent_core.dll"),
    (Join-Path $BuildDir "$Config/industrial_agent_core.dll")
) $binDir | Out-Null

Copy-FirstExisting @(
    (Join-Path $BuildDir "lib/$Config/industrial_agent_core.lib"),
    (Join-Path $BuildDir "lib/industrial_agent_core.lib"),
    (Join-Path $BuildDir "$Config/industrial_agent_core.lib")
) $libDir | Out-Null

Copy-FirstExisting @(
    (Join-Path $BuildDir "bin/$Config/client_test_defect.exe"),
    (Join-Path $BuildDir "bin/client_test_defect.exe"),
    (Join-Path $BuildDir "$Config/client_test_defect.exe")
) $binDir | Out-Null

Copy-FirstExisting @(
    (Join-Path $BuildDir "bin/$Config/third_party_simulator.exe"),
    (Join-Path $BuildDir "bin/third_party_simulator.exe"),
    (Join-Path $BuildDir "$Config/third_party_simulator.exe")
) $binDir | Out-Null

Copy-Item (Join-Path $CppDir "examples/client_test_defect.cpp") -Destination $examplesDir -Force
Copy-Item (Join-Path $CppDir "examples/third_party_simulator.cpp") -Destination $examplesDir -Force

Copy-Item (Join-Path $RootDir "docs/THIRD_PARTY_CPP_USAGE.md") -Destination $docsDir -Force
Copy-Item (Join-Path $RootDir "docs/THIRD_PARTY_CPP_OPERATION_GUIDE.md") -Destination $docsDir -Force
Copy-Item (Join-Path $RootDir "docs/CXX_INTEGRATION.md") -Destination $docsDir -Force
Copy-Item (Join-Path $RootDir "docs/THIRD_PARTY_CPP_WINDOWS_SDK.md") -Destination $docsDir -Force

Copy-Item (Join-Path $RootDir "data_example/log_snippet.txt") -Destination $dataExampleDir -Force
Copy-Item (Join-Path $RootDir "tests/fixtures/defect_golden/t1_snippet_slim.json") -Destination $fixtureDir -Force

$readmePath = Join-Path $OutDir "README_WINDOWS.md"
@"
# 第三方 C++ Windows SDK

本包是缺陷检测 Agent 的 Windows SDK 交付形态，面向 Windows x64 / MSVC 宿主软件。

核心文件：

- include/industrial_agent/c_api/defect_analysis.h
- bin/industrial_agent_core.dll
- lib/industrial_agent_core.lib
- examples/client_test_defect.cpp
- examples/third_party_simulator.cpp
- docs/THIRD_PARTY_CPP_WINDOWS_SDK.md

推荐主接口：

- industrial_agent_analyze_defect()
- industrial_agent_free_string()

示例：

```powershell
bin/third_party_simulator.exe --case t1 --invoke-llm 0
```

首版建议先使用 invoke_llm=0 验证确定性统计链路。启用 LLM 前，请确认 libcurl 运行时依赖和 DashScope 环境变量。
"@ | Set-Content -Path $readmePath -Encoding UTF8

$zipPath = "$OutDir.zip"
if (Test-Path $zipPath) {
    Remove-Item $zipPath -Force
}
Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zipPath -Force

Write-Host "Package directory: $OutDir"
Write-Host "Package archive:   $zipPath"
