# Apollo updates

Apollo can check its own release channel and notify you when a newer version is
available. On Windows it can also download and install a verified portable update
with minimal user interaction.

## Update notifications

- The **Home** dashboard has an **Updates** panel. It shows the latest stable
  release, an optional pre-release, release notes, and a download link.
- The top navigation bar shows an update badge when a newer release is available.
- The background checker refreshes release information once per day and after
  startup. A system-tray notification is shown once per release. The Web UI reads
  the cached result, so opening or refreshing the dashboard does not contact GitHub.
- Use **Check for updates** in the dashboard to force a check immediately.
- Enable **Settings > General > Notify pre-releases** to include pre-releases in
  update notifications. Pre-releases are ignored while this option is disabled.
- The checker reads the public GitHub releases API for
  `leonidas10009/Apollo_2026`. No account or personal token is required.

The check is read-only. Without the assisted update step below, **Descargar** opens
the GitHub release page so you can install the package manually.

## Assisted update (Windows)

The **Update now** button is shown when the running build can update itself:

1. Apollo downloads the `win64-portable.zip` asset for the selected release.
2. The download is rejected unless its SHA-256 value matches the asset digest
   reported by the GitHub API.
3. A detached PowerShell helper stops Apollo, creates a backup under
   `updates\backup-<version>-<timestamp>`, extracts the portable package, and
   replaces the application files. The `config` directory and existing backups are
   never replaced.
4. The helper restarts the Apollo service. If any step fails, it restores the backup
   and restarts the previous version.

The helper is shipped as `scripts\update-apollo.ps1` and runs with the privileges of
the Apollo service. It is launched outside the service job object, so stopping
`ApolloService` does not terminate the updater halfway through the copy. If Apollo
is running as a portable application instead of a service, it must be started as
administrator for the assisted update to be available.

### Local development builds

A version containing `dirty` (for example `1.0.2-dirty`) is a local development
build. Apollo will not select an update automatically for the same base version, and
the assisted update asks for explicit confirmation before replacing the local build
with a newer official release. A same-version official build does not replace a
dirty local build; rebuild or reinstall explicitly if that is required.

### After the restart

The update status is written to `updates\last-update.json`. The Web UI shows a
success or failure message after Apollo comes back online. The downloaded package
and the last backup are kept under the `updates` directory for troubleshooting and
manual rollback.

## Security notes

- Updates are downloaded over HTTPS from the GitHub release asset URL.
- Every package is verified against the SHA-256 digest returned by the GitHub API.
  If a release does not publish a digest, the assisted update is refused.
- The assisted update is available only through the authenticated Web UI and only
  for newer versions.
- The helper replaces application files only. It does not modify `config`,
  paired-client state, credentials, or application data.
