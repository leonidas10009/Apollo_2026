param(
  [Parameter(Mandatory = $true)][string]$RootDir,
  [Parameter(Mandatory = $true)][string]$ZipPath,
  [Parameter(Mandatory = $true)][string]$Version,
  [string]$ServiceName = 'ApolloService',
  [string]$StatusPath = '',
  [int]$UseService = 1,
  [int]$ProcessId = 0,
  [int]$DelaySeconds = 5
)

$ErrorActionPreference = 'Stop'
$RootDir = [System.IO.Path]::GetFullPath($RootDir)
$UpdatesDir = Join-Path $RootDir 'updates'
$Robocopy = Join-Path $env:SystemRoot 'System32\robocopy.exe'
New-Item -ItemType Directory -Path $UpdatesDir -Force | Out-Null

$previousVersion = ''
$installedVersionPath = Join-Path $RootDir 'version'
if (Test-Path -LiteralPath $installedVersionPath) {
  $previousVersion = (Get-Content -LiteralPath $installedVersionPath -Raw).Trim()
}

if ([string]::IsNullOrWhiteSpace($StatusPath)) {
  $StatusPath = Join-Path $UpdatesDir 'last-update.json'
}

$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$logPath = Join-Path $UpdatesDir ("update-{0}-{1}.log" -f $Version, $timestamp)
$extractDir = Join-Path $UpdatesDir ("extract-{0}" -f $Version)
$backupDir = Join-Path $UpdatesDir ("backup-{0}-{1}" -f $Version, $timestamp)
$backupReady = $false
$transcriptStarted = $false
$wasService = $false
$protectedEntries = @('config', 'updates')
$backedUpEntries = @()
$createdEntries = @()

function Write-Status([string]$State, [string]$Message) {
  # Status reporting must never abort an update. Write a sibling temporary file
  # first so the Web UI cannot read a half-written JSON document during the
  # Apollo restart window.
  try {
    $status = [ordered]@{
      state = $State
      message = $Message
      version = $Version
      installed_version = $previousVersion
      updated_at = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    }
    $json = $status | ConvertTo-Json -Depth 3
    $tempPath = "$StatusPath.helper.tmp"
    [System.IO.File]::WriteAllText($tempPath, $json, [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tempPath -Destination $StatusPath -Force
  } catch {
    Write-Warning "Unable to write update status: $($_.Exception.Message)"
  }
}

function Stop-Apollo {
  if ($UseService -eq 1) {
    $service = Get-Service -Name $ServiceName -ErrorAction SilentlyContinue
    if ($service) {
      if ($service.Status -ne 'Stopped') {
        Stop-Service -Name $ServiceName -Force
        $service.WaitForStatus('Stopped', [TimeSpan]::FromMinutes(2))
      }
      return $true
    }
  }

  if ($ProcessId -gt 0) {
    Stop-Process -Id $ProcessId -Force -ErrorAction SilentlyContinue
  } else {
    Get-Process -Name 'apollo' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
  }
  Start-Sleep -Seconds 3
  return $false
}

function Start-Apollo([bool]$WasService) {
  if ($WasService) {
    Start-Service -Name $ServiceName
    (Get-Service -Name $ServiceName).WaitForStatus('Running', [TimeSpan]::FromMinutes(2))
  } else {
    Start-Process -FilePath (Join-Path $RootDir 'apollo.exe') -WorkingDirectory $RootDir -WindowStyle Hidden
  }
}

function Copy-Tree([string]$Source, [string]$Destination) {
  if (-not (Test-Path -LiteralPath $Source)) {
    return
  }

  New-Item -ItemType Directory -Path $Destination -Force | Out-Null
  & $Robocopy $Source $Destination /E /COPY:DAT /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($LASTEXITCODE -ge 8) {
    throw "robocopy failed with exit code $LASTEXITCODE while copying $Source"
  }
}

function Restore-Backup {
  if (-not $backupReady) {
    return
  }

  foreach ($name in $backedUpEntries) {
    $source = Join-Path $backupDir $name
    $destination = Join-Path $RootDir $name
    if (-not (Test-Path -LiteralPath $source)) {
      continue
    }

    if (Test-Path -LiteralPath $source -PathType Container) {
      New-Item -ItemType Directory -Path $destination -Force | Out-Null
      & $Robocopy $source $destination /MIR /COPY:DAT /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
      if ($LASTEXITCODE -ge 8) {
        throw "robocopy failed with exit code $LASTEXITCODE while restoring $source"
      }
    } else {
      Copy-Item -LiteralPath $source -Destination $destination -Force
    }
  }

  # Remove files or directories that the failed update introduced, so the
  # installation matches the backup rather than a half-merged package.
  foreach ($name in $createdEntries) {
    $destination = Join-Path $RootDir $name
    if (Test-Path -LiteralPath $destination) {
      Remove-Item -LiteralPath $destination -Recurse -Force -ErrorAction SilentlyContinue
    }
  }
}

function Remove-UpdateArtifacts {
  Remove-Item -LiteralPath $extractDir -Recurse -Force -ErrorAction SilentlyContinue
  Remove-Item -LiteralPath $ZipPath -Force -ErrorAction SilentlyContinue

  # Keep recent backups and logs for rollback and support, but stop the update
  # directory from growing without a bound.
  $cutoff = (Get-Date).AddDays(-30)
  Get-ChildItem -LiteralPath $UpdatesDir -Directory -Filter 'backup-*' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -lt $cutoff } |
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
  Get-ChildItem -LiteralPath $UpdatesDir -File -Filter 'update-*.log' -ErrorAction SilentlyContinue |
    Where-Object { $_.LastWriteTime -lt $cutoff } |
    Remove-Item -Force -ErrorAction SilentlyContinue
}

try {
  try {
    Start-Transcript -Path $logPath -Force | Out-Null
    $transcriptStarted = $true
  } catch {
    # The update must still work when transcript logging is unavailable.
  }

  Write-Status 'applying' 'Preparing update...'
  Start-Sleep -Seconds $DelaySeconds

  if (-not (Test-Path -LiteralPath $ZipPath)) {
    throw "Update package not found: $ZipPath"
  }

  # Extract and validate while Apollo is still running. An invalid package must
  # not cause downtime or a rollback.
  Write-Status 'applying' 'Extracting update...'
  if (Test-Path -LiteralPath $extractDir) {
    Remove-Item -LiteralPath $extractDir -Recurse -Force
  }
  Expand-Archive -LiteralPath $ZipPath -DestinationPath $extractDir -Force

  $sourceRoot = Join-Path $extractDir 'Apollo'
  if (-not (Test-Path -LiteralPath (Join-Path $sourceRoot 'apollo.exe'))) {
    $sourceRoot = $extractDir
  }
  if (-not (Test-Path -LiteralPath (Join-Path $sourceRoot 'apollo.exe'))) {
    throw 'The update package does not contain apollo.exe'
  }

  $packageVersionPath = Join-Path $sourceRoot 'version'
  if (Test-Path -LiteralPath $packageVersionPath) {
    $packageVersion = (Get-Content -LiteralPath $packageVersionPath -Raw).Trim()
    if ($packageVersion -and $packageVersion -ne $Version) {
      throw "The update package contains version '$packageVersion' but $Version was requested"
    }
  }

  # Mirror every package entry except user data. A hardcoded file list silently
  # leaves new runtime files and licenses behind when a release adds them.
  $sourceEntries = @(Get-ChildItem -LiteralPath $sourceRoot -Force | Where-Object { $protectedEntries -notcontains $_.Name })
  $managedNames = @($sourceEntries | ForEach-Object { $_.Name })
  if ($managedNames -notcontains 'version') {
    $managedNames += 'version'
  }

  Write-Status 'applying' 'Stopping Apollo...'
  $wasService = Stop-Apollo

  Write-Status 'applying' 'Creating backup...'
  New-Item -ItemType Directory -Path $backupDir -Force | Out-Null
  foreach ($name in $managedNames) {
    $destination = Join-Path $RootDir $name
    if (-not (Test-Path -LiteralPath $destination)) {
      $createdEntries += $name
      continue
    }

    if (Test-Path -LiteralPath $destination -PathType Container) {
      Copy-Tree $destination (Join-Path $backupDir $name)
    } else {
      Copy-Item -LiteralPath $destination -Destination (Join-Path $backupDir $name) -Force
    }
    $backedUpEntries += $name
  }
  $backupReady = $true

  Write-Status 'applying' 'Copying update...'
  foreach ($entry in $sourceEntries) {
    $destination = Join-Path $RootDir $entry.Name
    if ($entry.PSIsContainer) {
      Copy-Tree $entry.FullName $destination
    } else {
      Copy-Item -LiteralPath $entry.FullName -Destination $destination -Force
    }
  }

  # The portable package does not always ship a version file; keep the
  # installed version in sync with the release that was actually applied.
  [System.IO.File]::WriteAllText(
    (Join-Path $RootDir 'version'),
    "$Version`n",
    [System.Text.UTF8Encoding]::new($false)
  )

  Write-Status 'applying' 'Starting Apollo...'
  Start-Apollo $wasService

  Write-Status 'success' "Apollo updated to $Version"
} catch {
  $message = $_.Exception.Message
  Write-Status 'failed' $message

  try {
    if ($backupReady) {
      Write-Status 'failed' "Update failed; restoring the previous version: $message"
      Stop-Apollo | Out-Null
      Restore-Backup
      Start-Apollo $wasService
      Write-Status 'failed' "Update failed and the previous version was restored: $message"
    } elseif ($UseService -eq 1) {
      $service = Get-Service -Name $ServiceName -ErrorAction SilentlyContinue
      if ($service -and $service.Status -eq 'Stopped') {
        Start-Service -Name $ServiceName
      }
    }
  } catch {
    Write-Status 'failed' "Update failed and rollback also failed: $($_.Exception.Message)"
  }

  exit 1
} finally {
  if ($transcriptStarted) {
    try {
      Stop-Transcript | Out-Null
    } catch {
      # Ignore transcript cleanup errors.
    }
  }

  try {
    Remove-UpdateArtifacts
  } catch {
    Write-Warning "Unable to clean update artifacts: $($_.Exception.Message)"
  }
}
