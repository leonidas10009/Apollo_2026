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
New-Item -ItemType Directory -Path $UpdatesDir -Force | Out-Null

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

function Write-Status([string]$State, [string]$Message) {
  # Status reporting must never abort an update. Write a sibling temporary file
  # first so the Web UI cannot read a half-written JSON document during the
  # Apollo restart window.
  try {
    $status = [ordered]@{
      state = $State
      message = $Message
      version = $Version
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
  robocopy $Source $Destination /E /COPY:DAT /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
  if ($LASTEXITCODE -ge 8) {
    throw "robocopy failed with exit code $LASTEXITCODE while copying $Source"
  }
}

function Restore-Backup {
  if (-not $backupReady) {
    return
  }

  $files = @('apollo.exe', 'zlib1.dll', 'CREDITS.md', 'LICENSE', 'NOTICE', 'version')
  foreach ($file in $files) {
    $source = Join-Path $backupDir $file
    if (Test-Path -LiteralPath $source) {
      Copy-Item -LiteralPath $source -Destination (Join-Path $RootDir $file) -Force
    }
  }

  $directories = @('assets', 'scripts', 'drivers', 'tools')
  foreach ($directory in $directories) {
    $source = Join-Path $backupDir $directory
    if (Test-Path -LiteralPath $source) {
      $destination = Join-Path $RootDir $directory
      New-Item -ItemType Directory -Path $destination -Force | Out-Null
      robocopy $source $destination /MIR /COPY:DAT /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
      if ($LASTEXITCODE -ge 8) {
        throw "robocopy failed with exit code $LASTEXITCODE while restoring $source"
      }
    }
  }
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

  Write-Status 'applying' 'Stopping Apollo...'
  $wasService = Stop-Apollo

  Write-Status 'applying' 'Creating backup...'
  New-Item -ItemType Directory -Path $backupDir -Force | Out-Null
  $files = @('apollo.exe', 'zlib1.dll', 'CREDITS.md', 'LICENSE', 'NOTICE', 'version')
  foreach ($file in $files) {
    $source = Join-Path $RootDir $file
    if (Test-Path -LiteralPath $source) {
      Copy-Item -LiteralPath $source -Destination (Join-Path $backupDir $file) -Force
    }
  }
  $directories = @('assets', 'scripts', 'drivers', 'tools')
  foreach ($directory in $directories) {
    $source = Join-Path $RootDir $directory
    if (Test-Path -LiteralPath $source) {
      Copy-Tree $source (Join-Path $backupDir $directory)
    }
  }
  $backupReady = $true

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

  Write-Status 'applying' 'Copying update...'
  foreach ($file in $files) {
    $source = Join-Path $sourceRoot $file
    if (Test-Path -LiteralPath $source) {
      Copy-Item -LiteralPath $source -Destination (Join-Path $RootDir $file) -Force
    }
  }
  foreach ($directory in $directories) {
    Copy-Tree (Join-Path $sourceRoot $directory) (Join-Path $RootDir $directory)
  }

  Write-Status 'applying' 'Starting Apollo...'
  Start-Apollo $wasService

  Remove-Item -LiteralPath $extractDir -Recurse -Force -ErrorAction SilentlyContinue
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
}
