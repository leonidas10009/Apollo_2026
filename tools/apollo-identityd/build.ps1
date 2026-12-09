param(
    [switch] $FrameworkDependent,
    [string] $Output = (Join-Path $PSScriptRoot 'out')
)

$ErrorActionPreference = 'Stop'
$project = Join-Path $PSScriptRoot 'ApolloIdentityd.csproj'
$selfContained = if ($FrameworkDependent) { 'false' } else { 'true' }

if (Test-Path $Output) {
    Remove-Item $Output -Recurse -Force
}

dotnet publish $project `
    -c Release `
    -r win-x64 `
    --self-contained $selfContained `
    -p:DebugType=None `
    -p:DebugSymbols=false `
    -o $Output

Write-Host "Published Apollo identity sidecar to $Output"
