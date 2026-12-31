# 由 bot 的 !更新 指令呼叫：pull → build（成功才換新版）。
# 結束碼：0=已更新成功（bot 之後會自己結束，由看門狗重開）、1=pull 失敗／有衝突／本機有未提交修改、2=已是最新、3=編譯失敗（已還原）
# 注意：這個檔案必須存成「UTF-8 含 BOM」，不然 Windows PowerShell 5.1 會用 Big5 讀，中文會讓語法解析失敗。
param([Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference = "Continue"
Set-Location $Root

# build/Release 底下是 bot 執行中一直在寫的存檔（json 等），不算「未提交的修改」
$dirty = git status --porcelain --untracked-files=no | Where-Object { $_ -notmatch '^\s*\S+\s+"?build/Release/' }
if ($dirty) { Write-Output "本機有未提交的程式碼修改，不自動更新："; Write-Output $dirty; exit 1 }

$old = (git rev-parse HEAD).Trim()
git fetch 2>&1 | Write-Output
$up = (git rev-parse '@{u}' 2>$null)
if ($LASTEXITCODE -ne 0 -or -not $up) { Write-Output "找不到上游分支，沒辦法更新。"; exit 1 }
$up = $up.Trim()
if ($old -eq $up) { Write-Output "已經是最新版（$($old.Substring(0,7))）。"; exit 2 }

# 有新版：先把本機正在用的存檔備份，還原成 git 版本好讓 pull 不被擋，pull 完再放回去（本機的即時資料優先）
$dataFiles = @(git diff --name-only -- build/Release)
$bak = Join-Path $env:TEMP ("dcbot_update_bak_" + (Get-Date -Format "yyyyMMdd_HHmmss"))
foreach ($f in $dataFiles) {
    $dst = Join-Path $bak $f
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item (Join-Path $Root $f) $dst -Force
}
if ($dataFiles.Count -gt 0) { git checkout -- build/Release 2>&1 | Write-Output }

$pullOut = git pull --ff-only 2>&1
$pullCode = $LASTEXITCODE
$pullOut | Write-Output
foreach ($f in $dataFiles) { Copy-Item (Join-Path $bak $f) (Join-Path $Root $f) -Force }
if ($pullCode -ne 0) { Write-Output "pull 失敗（可能有衝突或分支分歧），程式碼沒有改動，存檔已放回。"; exit 1 }
$new = (git rev-parse HEAD).Trim()
if ($old -eq $new) { Write-Output "已經是最新版（$($old.Substring(0,7))）。"; exit 2 }

$exe = Join-Path $Root "build\Release\dcbot.exe"
$oldExe = Join-Path $Root "build\Release\dcbot_old.exe"
if (Test-Path $oldExe) { Remove-Item $oldExe -Force -ErrorAction SilentlyContinue }
Rename-Item $exe "dcbot_old.exe"   # 執行中的 exe 被鎖，先改名讓 linker 能寫新檔

$buildOut = cmake --build build --config Release 2>&1
$code = $LASTEXITCODE
if ($code -ne 0 -or -not (Test-Path $exe)) {
    ($buildOut | Select-Object -Last 15) | Write-Output
    Write-Output "編譯失敗，已還原成舊版（程式碼回到 $($old.Substring(0,7))）。"
    if (Test-Path $exe) { Remove-Item $exe -Force -ErrorAction SilentlyContinue }
    Rename-Item $oldExe "dcbot.exe"
    foreach ($f in $dataFiles) { Copy-Item (Join-Path $bak $f) (Join-Path $Root $f) -Force }
    git reset --hard $old 2>&1 | Out-Null
    foreach ($f in $dataFiles) { Copy-Item (Join-Path $bak $f) (Join-Path $Root $f) -Force }
    exit 3
}
Write-Output "更新 $($old.Substring(0,7)) → $($new.Substring(0,7)) 編譯完成。"
git log --oneline "$old..$new" 2>&1 | Select-Object -First 8 | Write-Output
exit 0
