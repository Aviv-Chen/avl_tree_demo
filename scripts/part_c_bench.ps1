param(
    [int]$Runs = 7,
    [string]$ExePath = "cmake-build-release\wet_01.exe",
    [string]$OutDir = "tests\part_c"
)

$ErrorActionPreference = "Stop"
$env:PATH = "C:\Program Files\JetBrains\CLion 2025.2.4\bin\mingw\bin;" + $env:PATH

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$statuses = @("IDLE", "EN_ROUTE", "CHARGING")

function Shuffle-Array($arr, $rng) {
    $copy = @($arr)
    for ($i = $copy.Length - 1; $i -gt 0; $i--) {
        $j = $rng.Next(0, $i + 1)
        $tmp = $copy[$i]
        $copy[$i] = $copy[$j]
        $copy[$j] = $tmp
    }
    return $copy
}

function Write-Lines($path, $lines) {
    [System.IO.File]::WriteAllLines((Join-Path (Get-Location) $path), $lines)
}

Write-Host "=== Generating Part C Workloads in $OutDir ==="

# -----------------------------------------------------------------------------
# Case 1: Monotonic Ascending Insertion (N = 10,000 and visual N = 25)
# -----------------------------------------------------------------------------
$c1_10k = [System.Collections.Generic.List[string]]::new(10002)
$c1_10k.Add("# Part C Case 1: 10,000 Monotonic Ascending Inserts (10001..20000)")
for ($p = 10001; $p -le 20000; $p++) {
    $c1_10k.Add("INSERT $p $($statuses[$p % 3])")
}
Write-Lines "$OutDir\case1_monotonic_10k.txt" $c1_10k

$c1_25 = [System.Collections.Generic.List[string]]::new(27)
$c1_25.Add("# Part C Case 1 (Visual N = 25): Ascending 10001..10025")
for ($p = 10001; $p -le 10025; $p++) {
    $c1_25.Add("INSERT $p $($statuses[$p % 3])")
}
Write-Lines "$OutDir\case1_monotonic_25.txt" $c1_25

# -----------------------------------------------------------------------------
# Case 2: Read-Heavy Workload (5,000 random inserts + 50,000 FINDs: 80% recent 1,000, 20% uniform)
# -----------------------------------------------------------------------------
$rng2 = [System.Random]::new(202602)
$pool2 = Shuffle-Array (100000..199999 | Select-Object -First 100000) $rng2
$inserted2 = $pool2[0..4999]
$recent2 = $inserted2[4000..4999]

$c2_full = [System.Collections.Generic.List[string]]::new(55005)
$c2_full.Add("# Part C Case 2: 5,000 Random Inserts + 50,000 FINDs (80% last 1,000, 20% uniform)")
foreach ($p in $inserted2) {
    $c2_full.Add("INSERT $p $($statuses[$rng2.Next(0, 3)])")
}
for ($i = 0; $i -lt 50000; $i++) {
    if ($rng2.Next(0, 100) -lt 80) {
        $q = $recent2[$rng2.Next(0, $recent2.Length)]
    } else {
        $q = $inserted2[$rng2.Next(0, $inserted2.Length)]
    }
    $c2_full.Add("FIND $q")
}
Write-Lines "$OutDir\case2_read_heavy_55k.txt" $c2_full

$c2_25 = [System.Collections.Generic.List[string]]::new(60)
$c2_25.Add("# Part C Case 2 (Visual N = 25): 25 Random Inserts + 25 FINDs (80% last 5, 20% uniform)")
$rng2v = [System.Random]::new(202625)
$ins2v = Shuffle-Array (101..150) $rng2v | Select-Object -First 25
$rec2v = $ins2v[20..24]
foreach ($p in $ins2v) {
    $c2_25.Add("INSERT $p $($statuses[$rng2v.Next(0, 3)])")
}
for ($i = 0; $i -lt 25; $i++) {
    $q = if ($rng2v.Next(0, 100) -lt 80) { $rec2v[$rng2v.Next(0, $rec2v.Length)] } else { $ins2v[$rng2v.Next(0, $ins2v.Length)] }
    $c2_25.Add("FIND $q")
}
Write-Lines "$OutDir\case2_read_heavy_25.txt" $c2_25

# -----------------------------------------------------------------------------
# Case 3: Repeated Insertions & Removals (Churn)
# 4,000 evenly spaced keys (10000..49990 step 10) in random order + 5,000 cycles of:
#   INSERT 30001..30004, FIND 30004, REMOVE 30001..30004
# -----------------------------------------------------------------------------
$rng3 = [System.Random]::new(202603)
$base3 = New-Object int[] 4000
for ($i = 0; $i -lt 4000; $i++) { $base3[$i] = 10000 + $i * 10 }
$base3 = Shuffle-Array $base3 $rng3

$c3_full = [System.Collections.Generic.List[string]]::new(49010)
$c3_full.Add("# Part C Case 3: 4,000 Spaced Random Base Keys + 5,000 Local Churn Cycles (30001..30004)")
foreach ($p in $base3) {
    $c3_full.Add("INSERT $p $($statuses[$rng3.Next(0, 3)])")
}
for ($cyc = 0; $cyc -lt 5000; $cyc++) {
    $c3_full.Add("INSERT 30001 IDLE")
    $c3_full.Add("INSERT 30002 EN_ROUTE")
    $c3_full.Add("INSERT 30003 CHARGING")
    $c3_full.Add("INSERT 30004 IDLE")
    $c3_full.Add("FIND 30004")
    $c3_full.Add("REMOVE 30001")
    $c3_full.Add("REMOVE 30002")
    $c3_full.Add("REMOVE 30003")
    $c3_full.Add("REMOVE 30004")
}
Write-Lines "$OutDir\case3_churn_49k.txt" $c3_full

$rng3v = [System.Random]::new(202635)
$base3v = New-Object int[] 25
for ($i = 0; $i -lt 25; $i++) { $base3v[$i] = 100 + $i * 10 }
$base3v = Shuffle-Array $base3v $rng3v
$c3_25 = [System.Collections.Generic.List[string]]::new(60)
$c3_25.Add("# Part C Case 3 (Visual N = 25): 25 Spaced Keys + 2 Churn Cycles around 221..224")
foreach ($p in $base3v) {
    $c3_25.Add("INSERT $p $($statuses[$rng3v.Next(0, 3)])")
}
for ($cyc = 0; $cyc -lt 2; $cyc++) {
    $c3_25.Add("INSERT 221 IDLE")
    $c3_25.Add("INSERT 222 EN_ROUTE")
    $c3_25.Add("INSERT 223 CHARGING")
    $c3_25.Add("INSERT 224 IDLE")
    $c3_25.Add("FIND 224")
    $c3_25.Add("REMOVE 221")
    $c3_25.Add("REMOVE 222")
    $c3_25.Add("REMOVE 223")
    $c3_25.Add("REMOVE 224")
}
Write-Lines "$OutDir\case3_churn_25.txt" $c3_25

# -----------------------------------------------------------------------------
# Case 4: Mixed Fleet Ops (35% INSERT, 35% FIND, 15% UPDATE_STATUS, 15% REMOVE)
# 4A: Uniform over [100000, 999999]
# 4B: Skewed Hot-Key (80% in narrow 200-plate hot range [500000, 500199], 20% uniform)
# -----------------------------------------------------------------------------
function Generate-Mixed($seed, $count, $isHotspot, $headerComment) {
    $rng = [System.Random]::new($seed)
    $lines = [System.Collections.Generic.List[string]]::new($count + 2)
    $lines.Add($headerComment)

    $hotKeys = 500000..500199
    $insertedUniform = [System.Collections.Generic.List[int]]::new()

    for ($i = 0; $i -lt $count; $i++) {
        $opRoll = $rng.Next(0, 100)
        $pickHot = $isHotspot -and ($rng.Next(0, 100) -lt 80)

        if ($opRoll -lt 35) {
            # INSERT (35%)
            $p = if ($pickHot) { $hotKeys[$rng.Next(0, $hotKeys.Length)] } else { $rng.Next(100000, 1000000) }
            $lines.Add("INSERT $p $($statuses[$rng.Next(0, 3)])")
            if (-not $pickHot) { $insertedUniform.Add($p) }
        } elseif ($opRoll -lt 70) {
            # FIND (35%)
            if ($pickHot) {
                $p = $hotKeys[$rng.Next(0, $hotKeys.Length)]
            } elseif ($insertedUniform.Count -gt 0 -and $rng.Next(0, 100) -lt 70) {
                $p = $insertedUniform[$rng.Next(0, $insertedUniform.Count)]
            } else {
                $p = $rng.Next(100000, 1000000)
            }
            $lines.Add("FIND $p")
        } elseif ($opRoll -lt 85) {
            # UPDATE_STATUS (15%)
            if ($pickHot) {
                $p = $hotKeys[$rng.Next(0, $hotKeys.Length)]
            } elseif ($insertedUniform.Count -gt 0 -and $rng.Next(0, 100) -lt 70) {
                $p = $insertedUniform[$rng.Next(0, $insertedUniform.Count)]
            } else {
                $p = $rng.Next(100000, 1000000)
            }
            $lines.Add("UPDATE_STATUS $p $($statuses[$rng.Next(0, 3)])")
        } else {
            # REMOVE (15%)
            if ($pickHot) {
                $p = $hotKeys[$rng.Next(0, $hotKeys.Length)]
            } elseif ($insertedUniform.Count -gt 0 -and $rng.Next(0, 100) -lt 70) {
                $p = $insertedUniform[$rng.Next(0, $insertedUniform.Count)]
            } else {
                $p = $rng.Next(100000, 1000000)
            }
            $lines.Add("REMOVE $p")
        }
    }
    return $lines
}

Write-Lines "$OutDir\case4_mixed_uniform_10k.txt" (Generate-Mixed 202604 10000 $false "# Part C Case 4A: 10,000 Uniform Mixed Ops (35% INS, 35% FIND, 15% UPD, 15% REM)")
Write-Lines "$OutDir\case4_mixed_hotspot_10k.txt" (Generate-Mixed 202605 10000 $true  "# Part C Case 4B: 10,000 Hot-Key Skewed Mixed Ops (80% in 200-key range 500000..500199, 20% uniform)")

# Visual N = 25 for Case 4B (skewed hot cluster in [500, 507] vs wider [100, 999])
$rng4v = [System.Random]::new(202645)
$c4_25 = [System.Collections.Generic.List[string]]::new(35)
$c4_25.Add("# Part C Case 4 (Visual N = 25): Skewed Hot Cluster [500..509] + Random Keys")
for ($i = 0; $i -lt 25; $i++) {
    $p = if ($rng4v.Next(0, 100) -lt 65) { 500 + ($i % 10) } else { $rng4v.Next(100, 999) }
    $c4_25.Add("INSERT $p $($statuses[$i % 3])")
}
Write-Lines "$OutDir\case4_mixed_hotspot_25.txt" $c4_25

Write-Host "Workloads generated."

# -----------------------------------------------------------------------------
# Benchmark Runner (multi-run median for clean wall-clock timings)
# -----------------------------------------------------------------------------
function Run-BenchFile($name, $filePath, $numRuns) {
    $samples = @()
    for ($r = 0; $r -lt $numRuns; $r++) {
        $raw = & $ExePath --bench $filePath
        $samples += ($raw | ConvertFrom-Json)
    }
    # Structural metrics are deterministic; take median by pureWallNs for clean wall-clock timings
    $sortedE1 = $samples | Sort-Object { $_.engines[0].derived.pureWallNs }
    $sortedE2 = $samples | Sort-Object { $_.engines[1].derived.pureWallNs }
    $mid = [int][Math]::Floor($numRuns / 2)
    $rep1 = $sortedE1[$mid].engines[0]
    $rep2 = $sortedE2[$mid].engines[1]

    return [PSCustomObject]@{
        name = $name
        file = $filePath
        executed = $samples[0].batchSummary.executed
        errors = $samples[0].batchSummary.errors
        e1 = $rep1
        e2 = $rep2
    }
}

Write-Host "`n=== Running Part C Benchmarks ($Runs runs each, reporting median wall-clock) ==="
$results = @(
    (Run-BenchFile "Case 1: Monotonic Ascending (10k)" "$OutDir\case1_monotonic_10k.txt" $Runs),
    (Run-BenchFile "Case 2: Read-Heavy 80/20 (5k ins + 50k find)" "$OutDir\case2_read_heavy_55k.txt" $Runs),
    (Run-BenchFile "Case 3: Local Churn (4k base + 5k cycles)" "$OutDir\case3_churn_49k.txt" $Runs),
    (Run-BenchFile "Case 4A: Mixed Uniform (10k)" "$OutDir\case4_mixed_uniform_10k.txt" $Runs),
    (Run-BenchFile "Case 4B: Mixed Hot-Key 80/20 (10k)" "$OutDir\case4_mixed_hotspot_10k.txt" $Runs)
)

# -----------------------------------------------------------------------------
# Case 2b: Read-to-Write Ratio Crossover Sweep (5,000 random inserts + R * 5,000 FINDs)
# -----------------------------------------------------------------------------
Write-Host "`n=== Running Case 2b Read:Write Crossover Sweep ==="
$ratios = @(0, 1, 2, 4, 6, 8, 10, 15, 20, 30)
$sweep = @()
foreach ($ratio in $ratios) {
    $findCount = $ratio * 5000
    $tmpLines = [System.Collections.Generic.List[string]]::new(5000 + $findCount)
    foreach ($p in $inserted2) {
        $tmpLines.Add("INSERT $p IDLE")
    }
    $rngS = [System.Random]::new(9000 + $ratio)
    for ($i = 0; $i -lt $findCount; $i++) {
        $q = if ($rngS.Next(0, 100) -lt 80) { $recent2[$rngS.Next(0, $recent2.Length)] } else { $inserted2[$rngS.Next(0, $inserted2.Length)] }
        $tmpLines.Add("FIND $q")
    }
    $tmpPath = "$OutDir\_tmp_sweep_$ratio.txt"
    Write-Lines $tmpPath $tmpLines
    $res = Run-BenchFile "Ratio ${ratio}:1" $tmpPath $Runs
    Remove-Item $tmpPath -ErrorAction SilentlyContinue

    $t1ms = [Math]::Round($res.e1.derived.pureWallNs / 1e6, 3)
    $t2ms = [Math]::Round($res.e2.derived.pureWallNs / 1e6, 3)
    $delta = if ($res.e1.derived.pureWallNs -gt 0) {
        [Math]::Round((($res.e2.derived.pureWallNs - $res.e1.derived.pureWallNs) / $res.e1.derived.pureWallNs) * 100.0, 2)
    } else { 0 }

    $sweep += [PSCustomObject]@{
        ratio = "${ratio}:1"
        inserts = 5000
        finds = $findCount
        e1WallMs = $t1ms
        e2WallMs = $t2ms
        deltaPct = $delta
        faster = if ($t1ms -lt $t2ms) { "k=1 (AVL)" } elseif ($t2ms -lt $t1ms) { "k=4 (4-AVL)" } else { "Tie" }
        e1SearchVisited = $res.e1.metrics.nodesVisitedSearch
        e2SearchVisited = $res.e2.metrics.nodesVisitedSearch
    }
}

$outputObj = [PSCustomObject]@{
    runsPerCase = $Runs
    benchmarks = $results
    readWriteSweep = $sweep
}

$jsonOutPath = "$OutDir\part_c_raw_results.json"
$outputObj | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 $jsonOutPath
Write-Host "`nSaved raw JSON results to $jsonOutPath"

# Print crisp console summary
foreach ($b in $results) {
    $m1 = $b.e1.metrics; $m2 = $b.e2.metrics
    $d1 = $b.e1.derived; $d2 = $b.e2.derived
    $rotDelta = if ($m1.singleRotations -gt 0) { [Math]::Round((($m2.singleRotations - $m1.singleRotations) / $m1.singleRotations) * 100, 2) } else { 0 }
    $timeDelta = if ($d1.pureWallNs -gt 0) { [Math]::Round((($d2.pureWallNs - $d1.pureWallNs) / $d1.pureWallNs) * 100, 2) } else { 0 }
    Write-Host "`n--- $($b.name) ---"
    Write-Host ("  Rotations : E1={0} | E2={1} ({2}%)" -f $m1.singleRotations, $m2.singleRotations, $rotDelta)
    Write-Host ("  MaxHeight : E1={0} | E2={1} | CurHeight: E1={2} | E2={3}" -f $m1.maxObservedHeight, $m2.maxObservedHeight, $m1.currentHeight, $m2.currentHeight)
    Write-Host ("  Visited   : Search E1={0} vs E2={1} | Update E1={2} vs E2={3}" -f $m1.nodesVisitedSearch, $m2.nodesVisitedSearch, $m1.nodesVisitedUpdate, $m2.nodesVisitedUpdate)
    Write-Host ("  Ptr/Height: BalPtr E1={0} vs E2={1} | HeightUpd E1={2} vs E2={3}" -f $m1.balancingPointerChanges, $m2.balancingPointerChanges, $m1.heightUpdates, $m2.heightUpdates)
    Write-Host ("  PureWall  : E1={0:N3} ms | E2={1:N3} ms ({2}%)  [PerOpSum: {3:N3} vs {4:N3} ms]" -f ($d1.pureWallNs / 1e6), ($d2.pureWallNs / 1e6), $timeDelta, ($d1.totalWallTimeNs / 1e6), ($d2.totalWallTimeNs / 1e6))
}

Write-Host "`n--- Case 2b Read:Write Crossover Sweep ---"
$sweep | Format-Table -AutoSize
