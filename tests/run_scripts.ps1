# Runs every script in tests/scripts and compares its output with tests/expected.
# Usage (from the repo folder):
#   powershell -ExecutionPolicy Bypass -File tests\run_scripts.ps1 -Exe E:\PaperTrail\PaperTrail\x64\Debug\PaperTrail.exe
# Prints PASS or FAIL per script and the first differing line of a failure.
param([string]$Exe = "papertrail.exe")

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$failed = 0
foreach ($script in Get-ChildItem (Join-Path $root "scripts") -Filter *.txt) {
    $expectedFile = Join-Path (Join-Path $root "expected") $script.Name
    if (-not (Test-Path $expectedFile)) {
        Write-Output "SKIP $($script.BaseName) (no expected output)"
        continue
    }
    # run in a temp folder so fuzz_<seed>.txt files do not land in the repo
    Push-Location $env:TEMP
    $actual = @(& $Exe $script.FullName | Where-Object { $_ -notmatch '^allocations:' })
    Pop-Location
    $expected = @(Get-Content $expectedFile)
    $diff = $null
    $count = [Math]::Max($actual.Count, $expected.Count)
    for ($i = 0; $i -lt $count; $i++) {
        $a = if ($i -lt $actual.Count) { $actual[$i].TrimEnd() } else { "<missing>" }
        $e = if ($i -lt $expected.Count) { $expected[$i].TrimEnd() } else { "<missing>" }
        if ($a -ne $e) {
            $diff = "line $($i + 1): expected [$e] got [$a]"
            break
        }
    }
    if ($diff -eq $null) {
        Write-Output "PASS $($script.BaseName)"
    }
    else {
        Write-Output "FAIL $($script.BaseName): $diff"
        $failed++
    }
}
if ($failed -eq 0) { Write-Output "all scripts match" } else { Write-Output "$failed script(s) differ"; exit 1 }
