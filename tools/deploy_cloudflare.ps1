# ============================================================
# n2n-lan 安卓版官网 → Cloudflare Pages
#   站点：https://n2n-lan-android.pages.dev
#   源目录：docs\（index.html + assets\style.css）
# 用法：powershell -ExecutionPolicy Bypass -File tools\deploy_cloudflare.ps1
# 需要已设置环境变量 CLOUDFLARE_API_TOKEN（Pages:Edit 权限）
# ============================================================
$ErrorActionPreference = "Stop"

if (-not $env:CLOUDFLARE_API_TOKEN) {
    Write-Host "错误：未设置 CLOUDFLARE_API_TOKEN 环境变量" -ForegroundColor Red
    exit 1
}

# 本机网络对 api.cloudflare.com 的 IPv6 路径会挂住，强制 IPv4 优先
$env:NODE_OPTIONS = "--dns-result-order=ipv4first"

$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root "docs"
if (-not (Test-Path (Join-Path $dist "index.html"))) {
    Write-Host "错误：找不到 $dist\index.html" -ForegroundColor Red
    exit 1
}

Write-Host "[1/2] 部署 $dist 到 Pages 项目 n2n-lan-android ..." -ForegroundColor Cyan
npx -y wrangler@latest pages deploy $dist --project-name n2n-lan-android --branch main --commit-dirty=true
if ($LASTEXITCODE -ne 0) {
    Write-Host "部署失败，请检查上方错误信息。" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "[2/2] 完成，访问地址：" -ForegroundColor Green
Write-Host "  https://n2n-lan-android.pages.dev" -ForegroundColor Green
