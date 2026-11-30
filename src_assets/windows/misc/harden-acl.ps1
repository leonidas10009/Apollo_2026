<#
.SYNOPSIS
    Apply a least-privilege DACL to an Apollo installation.

.DESCRIPTION
    Apollo's Windows service runs as LocalSystem and reads its configuration,
    private key and paired-client state from a directory next to apollo.exe.
    The installer must not rely on inheritance from the parent directory:
    a portable copy or a custom install path can inherit "Authenticated Users:
    Modify", which allows a local user to replace the service binary or inject
    a paired client.

    This script:
      * removes inherited and stale explicit ACEs from the install root;
      * grants SYSTEM and Administrators full control;
      * grants Users/Authenticated Users read and execute on binaries/assets;
      * removes all user access from config, credentials and state.

    Run it elevated after files have been copied and configuration migrated.

.PARAMETER RootDir
    Directory containing apollo.exe and tools\sunshinesvc.exe.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File harden-acl.ps1 -RootDir "C:\Program Files\Apollo"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$RootDir
)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path -LiteralPath $RootDir).Path
$apollo = Join-Path $root 'apollo.exe'
$service = Join-Path $root 'tools\sunshinesvc.exe'
if (-not (Test-Path -LiteralPath $apollo) -or -not (Test-Path -LiteralPath $service)) {
    throw "Refusing to harden '$root': apollo.exe and tools\sunshinesvc.exe were not found."
}

$icacls = Join-Path $env:SystemRoot 'System32\icacls.exe'
if (-not (Test-Path -LiteralPath $icacls)) {
    throw "icacls.exe was not found under $env:SystemRoot\System32."
}

function Invoke-Icacls {
    param([Parameter(Mandatory = $true)][string[]]$Arguments)

    & $icacls @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "icacls failed with exit code $LASTEXITCODE for arguments: $($Arguments -join ' ')"
    }
}

function Set-ApolloAcl {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][bool]$AllowUsers
    )

    $item = Get-Item -LiteralPath $Path -Force
    # Inheritance flags are valid on directories. Applying "(OI)(CI)" to a
    # file makes icacls produce an empty DACL (equivalent to Everyone access),
    # so files receive plain rights instead.
    $inheritance = if ($item.PSIsContainer) { '(OI)(CI)' } else { '' }
    $arguments = @(
        $Path,
        '/inheritance:r',
        '/grant:r',
        "${system}:${inheritance}F",
        "${administrators}:${inheritance}F"
    )

    if ($AllowUsers) {
        $arguments += @(
            "${users}:${inheritance}RX",
            "${authenticatedUsers}:${inheritance}RX"
        )
    } else {
        $arguments += @(
            '/remove:g',
            $users,
            $authenticatedUsers
        )
    }

    $arguments += @('/C', '/Q')
    Invoke-Icacls $arguments
}

# SIDs are used instead of localized group names.
$system = '*S-1-5-18'
$administrators = '*S-1-5-32-544'
$users = '*S-1-5-32-545'
$authenticatedUsers = '*S-1-5-11'

Write-Host "Hardening Apollo installation: $root"

# 1. Collapse ACLs to the state inherited from the install parent.
Invoke-Icacls @($root, '/reset', '/T', '/C', '/Q')

# 2. Replace inheritance with an explicit, least-privilege DACL. Enumerate the
#    tree before changing ACLs so a locked directory cannot hide its children.
$rootItems = Get-ChildItem -LiteralPath $root -Recurse -Force -ErrorAction Stop |
    Sort-Object { $_.FullName.Length } -Descending
$config = Join-Path $root 'config'
$configItems = @()
if (Test-Path -LiteralPath $config) {
    $configItems = Get-ChildItem -LiteralPath $config -Recurse -Force -ErrorAction Stop |
        Sort-Object { $_.FullName.Length } -Descending
}

$configPrefix = $config.TrimEnd('\') + '\'
$isConfigItem = {
    param($item)
    $item.FullName.Equals($config, [StringComparison]::OrdinalIgnoreCase) -or
        $item.FullName.StartsWith($configPrefix, [StringComparison]::OrdinalIgnoreCase)
}

# Application files (excluding config) keep read/execute for normal users.
foreach ($item in $rootItems) {
    if (-not (& $isConfigItem $item)) {
        Set-ApolloAcl -Path $item.FullName -AllowUsers $true
    }
}

# 3. Configuration contains a private key, password hash and paired-client
#    certificates. No non-administrator account may read or modify it.
#    Process the precomputed children before locking the directory itself.
foreach ($item in $configItems) {
    Set-ApolloAcl -Path $item.FullName -AllowUsers $false
}
if (Test-Path -LiteralPath $config) {
    Set-ApolloAcl -Path $config -AllowUsers $false
}

# Lock the install root last.
Set-ApolloAcl -Path $root -AllowUsers $true

Write-Host "ACL hardening completed."
