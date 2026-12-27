# 本地 APK 构建脚本（免 wrapper 下载，复用已解压的 Gradle 9.5.0）。
# 用法：
#   pwsh tools/build_apk.ps1                       # debug 包（单包，含三个 ABI）
#   pwsh tools/build_apk.ps1 release                # release 包（需先配好 android/key.properties 签名）
#   pwsh tools/build_apk.ps1 release -SplitPerAbi   # release 包 + 按 ABI 拆分成 3 个 APK（发布用）
#
# 说明：Flutter 引擎产物默认从 storage.googleapis.com 拉取，国内会被墙/超时，
# 这里默认走官方国内镜像 storage.flutter-io.cn（可用 -StorageBaseUrl 覆盖）。
param(
    [ValidateSet('debug', 'release')]
    [string]$Mode = 'debug',
    [switch]$SplitPerAbi,
    [string]$StorageBaseUrl = 'https://storage.flutter-io.cn'
)

$ErrorActionPreference = 'Stop'

# 本机工具链（均在 D 盘）
$env:JAVA_HOME = 'D:\app\java17\jdk-17.0.21+9'
$env:ANDROID_HOME = 'D:\app\android-sdk'
$env:FLUTTER_STORAGE_BASE_URL = $StorageBaseUrl
$env:PATH = "$env:JAVA_HOME\bin;$env:PATH"

# 已解压的 Gradle 9.5.0（wrapper 缓存内）
$gradleHome = 'C:\Users\Administrator\.gradle\wrapper\dists\gradle-9.5.0-bin\7s5y2r9p9ahnwplswdmr05o95\gradle-9.5.0'
$projectRoot = Split-Path $PSScriptRoot -Parent

$task = "assemble$($Mode.Substring(0,1).ToUpper())$($Mode.Substring(1))"
$gradleArgs = @('-p', "$projectRoot\android", $task, '--no-daemon', '--console=plain')
if ($SplitPerAbi) {
    # 由 Flutter 插件自己配 splits；自写 splits 块会和插件注入的 abiFilters 冲突
    $gradleArgs += '-Psplit-per-abi=true'
}

& "$gradleHome\bin\gradle.bat" @gradleArgs
exit $LASTEXITCODE
