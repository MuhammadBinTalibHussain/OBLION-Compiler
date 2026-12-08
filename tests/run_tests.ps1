# ==========================================================================
#  OBLION compiler regression tests
#  For every example program the compiler is run with several option sets
#  (optimised / -O0, 3 / 4 / 8 registers).  Every run must produce exactly the
#  expected output stored in tests\expected\<name>.txt.  The error examples
#  must be rejected with the expected exit code.
#  usage:  powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1 [-Update]
# ==========================================================================
param([switch]$Update)
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "oblionc.exe"
$tmp = Join-Path $env:TEMP "oblion_tests"
New-Item -ItemType Directory -Force $tmp | Out-Null
$pass = 0; $fail = 0

$programs = @(
    @{ name = "demo";        input = $null },
    @{ name = "algorithms";  input = $null },
    @{ name = "calculator";  input = "calculator_input.txt" },
    @{ name = "matrix";      input = $null }
)
$variants = @(
    @(),
    @("-O0"),
    @("--regs", "3"),
    @("-O0", "--regs", "3"),
    @("--regs", "4")
)

foreach ($p in $programs) {
    $src = Join-Path $root "examples\$($p.name).on"
    if (-not (Test-Path $src)) { continue }
    $expectedFile = Join-Path $root "tests\expected\$($p.name).txt"
    foreach ($v in $variants) {
        $args = @($src, "--quiet", "-o", (Join-Path $tmp $p.name)) + $v
        if ($p.input) { $args += @("--input", (Join-Path $root "examples\$($p.input)")) }
        $out = (& $exe @args 2>&1 | Out-String).Replace("`r`n", "`n")
        $label = "$($p.name) $($v -join ' ')"
        if ($Update -and $v.Count -eq 0) {
            New-Item -ItemType Directory -Force (Split-Path $expectedFile) | Out-Null
            [IO.File]::WriteAllText($expectedFile, $out)
        }
        if (-not (Test-Path $expectedFile)) { Write-Host "  [SKIP] $label (no expected output)"; continue }
        $exp = [IO.File]::ReadAllText($expectedFile).Replace("`r`n", "`n")
        if ($out -eq $exp) { $pass++; Write-Host "  [PASS] $label" }
        else { $fail++; Write-Host "  [FAIL] $label" -ForegroundColor Red; Write-Host $out }
    }
}

# programs that must be rejected (exit code 1 = compile error, 2 = runtime error)
$errorCases = @(
    @{ name = "errors_lexical";  code = 1 },
    @{ name = "errors_syntax";   code = 1 },
    @{ name = "errors_semantic"; code = 1 },
    @{ name = "errors_runtime";  code = 2 }
)
foreach ($e in $errorCases) {
    $src = Join-Path $root "examples\$($e.name).on"
    if (-not (Test-Path $src)) { continue }
    & $exe $src --quiet -o (Join-Path $tmp $e.name) *> $null
    if ($LASTEXITCODE -eq $e.code) { $pass++; Write-Host "  [PASS] $($e.name) rejected (exit $LASTEXITCODE)" }
    else { $fail++; Write-Host "  [FAIL] $($e.name): exit $LASTEXITCODE, expected $($e.code)" -ForegroundColor Red }
}

Write-Host ""
Write-Host "passed: $pass   failed: $fail"
if ($fail -gt 0) { exit 1 }
