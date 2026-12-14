<#
.SYNOPSIS
    按《实验任务书》6.2 & 6.3 节目录规范一键整理并压缩提交附件：`学号_姓名_迷宫实验.zip`

.EXAMPLE
    .\pack_submission.ps1 -StudentId "324010XXXX" -StudentName "张三"
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$StudentId,

    [Parameter(Mandatory = $true)]
    [string]$StudentName
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$FolderName = "${StudentId}_${StudentName}_迷宫实验"
$StageBase = Join-Path $Root "dist_submission"
$PkgDir = Join-Path $StageBase $FolderName
$ZipPath = Join-Path $Root "${FolderName}.zip"

if (Test-Path $StageBase) { Remove-Item $StageBase -Recurse -Force }
if (Test-Path $ZipPath)   { Remove-Item $ZipPath -Force }

# 创建符合任务书 6.2 节英文小写子目录规范的目录树
New-Item -ItemType Directory -Path $PkgDir | Out-Null
New-Item -ItemType Directory -Path (Join-Path $PkgDir "src") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $PkgDir "src\code") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $PkgDir "maps\manual") | Out-Null
New-Item -ItemType Directory -Path (Join-Path $PkgDir "maps\generated") | Out-Null

# 1. 拷贝实验报告与 Prompt 清单到总目录根部
Copy-Item (Join-Path $Root "report\实验报告.md") (Join-Path $PkgDir "实验报告.md")
Copy-Item (Join-Path $Root "report\智能体交互提示词清单.md") (Join-Path $PkgDir "智能体交互提示词清单.md")

# 2. 拷贝 C 源码、UI 前端、Python RL 与构建脚本（排除编译产物 .exe）
Copy-Item (Join-Path $Root "build.bat") (Join-Path $PkgDir "build.bat")
Copy-Item (Join-Path $Root "start_studio.bat") (Join-Path $PkgDir "start_studio.bat")
Copy-Item (Join-Path $Root "code\c_core") (Join-Path $PkgDir "src\code\c_core") -Recurse
Copy-Item (Join-Path $Root "code\ui") (Join-Path $PkgDir "src\code\ui") -Recurse
Copy-Item (Join-Path $Root "code\rl") (Join-Path $PkgDir "src\code\rl") -Recurse
Copy-Item (Join-Path $Root "code\experiments") (Join-Path $PkgDir "src\code\experiments") -Recurse
# 同时在总目录保留 code 镜像路径，确保报告中的一键构建命令在解压后直接可运行
Copy-Item (Join-Path $Root "code\c_core") (Join-Path $PkgDir "code\c_core") -Recurse
Copy-Item (Join-Path $Root "code\ui") (Join-Path $PkgDir "code\ui") -Recurse
Copy-Item (Join-Path $Root "code\rl") (Join-Path $PkgDir "code\rl") -Recurse
Copy-Item (Join-Path $Root "code\experiments") (Join-Path $PkgDir "code\experiments") -Recurse

# 3. 拷贝测试地图集
if (Test-Path (Join-Path $Root "dataset\manual\*.txt")) {
    Copy-Item (Join-Path $Root "dataset\manual\*.txt") (Join-Path $PkgDir "maps\manual\")
}
if (Test-Path (Join-Path $Root "dataset\generated\*.txt")) {
    Copy-Item (Join-Path $Root "dataset\generated\*.txt") (Join-Path $PkgDir "maps\generated\")
}
if (Test-Path (Join-Path $Root "dataset\examples\*.txt")) {
    Copy-Item (Join-Path $Root "dataset\examples\*.txt") (Join-Path $PkgDir "maps\generated\")
}

# 4. 压缩为单个 ZIP 附件（内含同名总目录）
Compress-Archive -Path $PkgDir -DestinationPath $ZipPath -Force
Write-Host "[OK] 提交压缩包已生成: $ZipPath" -ForegroundColor Green
