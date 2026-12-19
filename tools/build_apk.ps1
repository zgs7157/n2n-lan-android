# 本地 APK 构建脚本（免 wrapper 下载，复用已解压的 Gradle 9.5.0）。
# 用法：
#   pwsh tools/build_apk.ps1            # debug 包
#   pwsh tools/build_apk.ps1 release    # release 包（需先配好签名）
param(
    [ValidateSet('debug', 'release')]
    [string]$Mode = 'debug'
)

$ErrorActionPreference = 'Stop'

# 本机工具链（均在 D 盘）
$env:JAVA_HOME = 'D:\app\java17\jdk-17.0.21+9'
$env:ANDROID_HOME = 'D:\app\android-sdk'
$env:PATH = "$env:JAVA_HOME\bin;$env:PATH"

# 已解压的 Gradle 9.5.0（wrapper 缓存内）
$gradleHome = 'C:\Users\Administrator\.gradle\wrapper\dists\gradle-9.5.0-bin\7s5y2r9p9ahnwplswdmr05o95\gradle-9.5.0'
$projectRoot = Split-Path $PSScriptRoot -Parent

$task = "assemble$($Mode.Substring(0,1).ToUpper())$($Mode.Substring(1))"

& "$gradleHome\bin\gradle.bat" -p "$projectRoot\android" $task --no-daemon --console=plain
exit $LASTEXITCODE
