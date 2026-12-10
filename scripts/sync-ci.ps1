# Sync staged GitHub Actions workflow files from ci/*.yml into .github/workflows/,
# push to remote, watch the triggered run, and auto-extract failed logs on failure.

param(
    [string]$Branch = "main",
    [string]$StageDir = "ci",
    [string]$Tag = "",
    [switch]$KeepStaged,
    [switch]$CopyFailedLogToClipboard
)

$ErrorActionPreference = "Stop"

Write-Host "[1/4] Pulling latest remote commits with rebase..." -ForegroundColor Cyan
git pull --rebase origin $Branch
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$stagedFiles = @()
if (Test-Path $StageDir) {
    $stagedFiles = Get-ChildItem -Path $StageDir -Filter "*.yml" -File
    $stagedFiles += Get-ChildItem -Path $StageDir -Filter "*.yaml" -File
}

if ($stagedFiles.Count -gt 0) {
    Write-Host "[2/4] Syncing $($stagedFiles.Count) workflow file(s) into .github/workflows/..." -ForegroundColor Cyan
    New-Item -ItemType Directory -Force -Path ".github/workflows" | Out-Null

    foreach ($file in $stagedFiles) {
        $src = "$StageDir/$($file.Name)"
        $dst = ".github/workflows/$($file.Name)"
        if ($KeepStaged) {
            Copy-Item -Force $src $dst
            git add $dst
        } else {
            git mv -f $src $dst
        }
    }

    $names = ($stagedFiles | ForEach-Object { $_.Name }) -join ", "
    git commit -m "ci: sync workflow(s) ($names)"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
    Write-Host "[2/4] No staged workflow files found in $StageDir/. Skipping move." -ForegroundColor Yellow
}

Write-Host "[3/4] Pushing branch $Branch..." -ForegroundColor Cyan
git push origin $Branch
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not [string]::IsNullOrWhiteSpace($Tag)) {
    Write-Host "Creating and pushing tag $Tag..." -ForegroundColor Cyan
    git tag $Tag
    git push origin $Tag
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    Write-Host "gh CLI not found; skipping workflow watch." -ForegroundColor Yellow
    exit 0
}

Write-Host "[4/4] Waiting for latest GitHub Actions run..." -ForegroundColor Cyan
Start-Sleep -Seconds 3

$runId = (gh run list --branch $Branch --limit 1 --json databaseId -q ".[0].databaseId")
if (-not [string]::IsNullOrWhiteSpace($Tag)) {
    $tagRunId = (gh run list --limit 1 --json databaseId -q ".[0].databaseId")
    if (-not [string]::IsNullOrWhiteSpace($tagRunId)) {
        $runId = $tagRunId
    }
}

if ([string]::IsNullOrWhiteSpace($runId)) {
    Write-Host "No workflow run found yet. Run 'gh run watch' manually." -ForegroundColor Yellow
    exit 0
}

gh run watch $runId --exit-status
if ($LASTEXITCODE -ne 0) {
    Write-Host ""
    Write-Host "Workflow run $runId failed. Extracting failed step logs..." -ForegroundColor Red
    $failedLog = gh run view $runId --log-failed
    if ($CopyFailedLogToClipboard -and (Get-Command Set-Clipboard -ErrorAction SilentlyContinue)) {
        $failedLog | Set-Clipboard
        Write-Host "Failed logs copied to clipboard (ready to paste back to your agent)." -ForegroundColor Yellow
    }
    Write-Output $failedLog
    exit 1
}

Write-Host "Workflow run $runId passed!" -ForegroundColor Green
