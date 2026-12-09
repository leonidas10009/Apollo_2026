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
- On Windows, the same startup and 24-hour check also looks for the Apollo HID
  driver ZIP and its release manifest. If the installed driver is older, the
  Home dashboard links to the ZIP; driver installation remains a separate
  manual action. See [Windows driver release and installation](windows-drivers.md).

The check is read-only. Without the assisted update step below, **Descargar** opens
the GitHub release page so you can install the package manually.

## Assisted update (Windows)

The **Update now** button is shown when the running build can update itself:

1. Apollo downloads the `win64-portable.zip` asset for the selected release.
2. The download is rejected unless its size matches the asset metadata and its
   SHA-256 value matches the digest reported by the GitHub API. The digest is
   computed incrementally and compared in standard lowercase hexadecimal order.
3. The portable package is extracted and validated before Apollo is stopped. A
   detached PowerShell helper then creates a backup under
   `updates\backup-<version>-<timestamp>`, stops Apollo, and mirrors every package
   entry except `config` and `updates`. This includes files added by future
   releases instead of relying on a hardcoded runtime file list. The helper also
   writes the installed `version` file.
4. The helper restarts the Apollo service. If any step fails, it restores the backup
   and restarts the previous version, removing files introduced by the failed
   attempt.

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
success or failure message after Apollo comes back online. The helper removes the
downloaded package after the attempt and keeps recent backups and transcripts under
the `updates` directory for troubleshooting and manual rollback. Backups and update
logs older than 30 days are pruned automatically.

## Security notes

- Updates are downloaded over HTTPS from the GitHub release asset URL.
- Every package is verified against the SHA-256 digest returned by the GitHub API.
  If a release does not publish a digest, the assisted update is refused.
- The assisted update is available only through the authenticated Web UI and only
  for newer versions.
- The helper replaces application files only. It does not modify `config`,
  paired-client state, credentials, or application data.
