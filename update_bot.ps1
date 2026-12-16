# 由 bot 的 !更新 指令呼叫：pull → build（成功才換新版）。
# 結束碼：0=已更新成功（bot 之後會自己結束，由看門狗重開）、1=pull 失敗／有衝突／本機有未提交修改、2=已是最新、3=編譯失敗（已還原）
param([Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference = "Continue"
Set-Location $Root

$dirty = git status --porcelain --untracked-files=no
if ($dirty) { Write-Output "本機有未提交的修改，不自動更新："; Write-Output $dirty; exit 1 }

$old = (git rev-parse HEAD).Trim()
git fetch 2>&1 | Write-Output
$pullOut = git pull --ff-only 2>&1
$pullOut | Write-Output
if ($LASTEXITCODE -ne 0) { Write-Output "pull 失敗（可能有衝突或分支分歧），沒有改動任何東西。"; exit 1 }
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
    git reset --hard $old 2>&1 | Out-Null
    exit 3
}
Write-Output "更新 $($old.Substring(0,7)) → $($new.Substring(0,7)) 編譯完成。"
git log --oneline "$old..$new" 2>&1 | Select-Object -First 8 | Write-Output
exit 0
