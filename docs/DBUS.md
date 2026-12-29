# Files1 consumer contract

Session bus: com.rtosta.DriveSync.Desktop
Object: /com/rtosta/DriveSync/Files
Interface: com.rtosta.DriveSync.Files1

| Member | Signature | Meaning |
|---|---|---|
| GetSyncRoots | out (tas) | Revision and complete absolute root paths |
| SyncRootsChanged | (tas) | Complete replacement |
| GetRootStates | out (ta{ss}) | Revision and complete path-to-state map |
| RootStatesChanged | (ta{ss}) | Complete replacement |
| GetRootProviders | out (ta{ss}) | Revision and complete path-to-provider map |
| RootProvidersChanged | (ta{ss}) | Complete replacement |
| OpenRoot | in (ss), no output | Absolute root path and action: open or problems |

Unknown or missing states use the generic root emblem when roots are confirmed, without a synchronization warning.
Inactive is derived from bus name absence, not a producer token. Closing a window
does not imply inactivity. Revisions are monotonic independently for each stream
within one owner lifetime. Signals must contain complete snapshots. Root paths must
match exactly across streams. The extension never activates the service for queries.
OpenRoot is a user action; desktop application launch is also attempted as fallback.
Unavailable optional methods cannot confirm synchronization.
Root paths (not states) are cached privately in the user cache directory; a successful
empty root snapshot clears the cache. Descendants are queried through GetFileStates as described below.

## Folders while DriveSync is not running

The extension remembers the roots and their logos while the service is away. DriveSync keeps a `.drivesync/root-*.json` file in each connected folder and removes it when the account is disconnected, so a folder that exists without that file is forgotten: it loses the emblem and the logo. A folder that is not mounted or cannot be read stays as it is. The check runs in a worker thread, when the module loads and when the service leaves the bus.

## Service logos

`GetRootProviders` maps each root to a provider id: `google`, `dropbox` or `onedrive`; other ids have no logo. An empty value means that DriveSync does not know the provider yet, and the folder stays as it is. A root absent from the map for three seconds loses its logo, because DriveSync publishes its roots gradually while it starts. Without the method, folders stay as they are.

The logo is a custom icon in the user's GVfs metadata, so nothing is written to the folder. The icon combines the `folder` icon of the current theme with the logo, in the color of the back of the folder or a shade of its front when both are similar, and is drawn again when the theme changes. Generated icons and the list of decorated folders are in `drivesync-nautilus` under the user data directory. `metadata::drivesync-icon` records the icon set by the extension: a custom icon that differs from it belongs to the user and is never changed. Nautilus does not follow metadata changes, so the extension sets the folder's current permissions again to make it read the icon.

## Manual smoke test

Run tests/mock_service.py with three existing absolute directory paths on a session
without DriveSync running. Inspect the three emblems and context menus in Nautilus.
Stop the mock and check inactive emblems; restart Nautilus and check cached roots.
Restart the mock with a different root list and check removal of old emblems.

## Compatibility and failure isolation

Root discovery and state discovery are independent optional capabilities. A confirmed root without a recognized state retains the generic emblem and Open DriveSync action. Unconfirmed roots while the service is present have no state emblem. Cached roots retain the inactive emblem when the service is absent. Only an explicit `attention` state produces the attention emblem. Missing methods, invalid replies, timeouts and launch failures are handled silently. OpenRoot failure falls back to launching the desktop application; stale replies are ignored. No synchronous D-Bus queries are performed by Nautilus callbacks.

`Files1.GetFileStates(as paths) -> a(sssd)` returns requested absolute local paths,
Engine item state, content availability and transfer fraction (`-1` when unknown).
Requests are bounded to 256 paths. The adapter batches asynchronous requests only for
paths it has never seen; there is no periodic polling. Requested paths become observed by
DriveSync, which emits `FileStatesChanged(t revision, a(sssd) states)` with only the
observed entries whose presented value changed. An empty state means DriveSync no longer
has details for that path. Omitted paths in a reply are remembered without details, so
redraws do not query them again. Signals with an older revision are ignored. Cached details
are pruned when the cache is full and Nautilus no longer holds the item; no filesystem
operation or synchronization decision is performed by the extension. A `remote-only` item
can also be `synced`. The optional DriveSync column displays current transfer progress in
whole percent. Column visibility is not an active progress-capability acknowledgement, so
the application retains native activation notifications.

Nautilus keeps an item and its emblem when the file is renamed, as at the end of a download,
and does not ask the extension about the new name. When a presented path loses its details,
the extension asks Nautilus to refresh that same item, which queries the new path.

Emblems are symbolic icons (`emblem-drivesync-*-symbolic`) because Nautilus draws them at 16 px with a dimmed style; the theme recolors foreground, `success`, `warning` and `error` classes. Roots map `synced`, `syncing`, `pending`, `attention` and inactivity to dedicated emblems, and confirmed roots in any other state to the generic cloud emblem. Descendants show emblems for `syncing`, `conflict` or `attention`, `remote-only` availability, and `synced` files with `local` availability; other states appear only in the DriveSync column.

Root `checking` is neutral, `syncing` indicates running mutations, `synced` indicates healthy idle operation, `pending` indicates intervention, and `attention` indicates a concrete problem. `hidden` means that the user wants no status on roots: they get no emblem, also while the service is away. Unknown states retain the generic management emblem. Omitted paths in complete file replies clear previously cached file status.

For transport acceptance against the installed production Flatpak, run `make
live-test`, quit DriveSync normally, then start it within 60 seconds. The observer
requires initial connection, cleared live state on owner loss and reconnection.
It uses the actual asynchronous adapter but stubs Nautilus file-info lookup;
visual emblems and menus still require a real Nautilus session. It prints counts,
never paths. Do not run it against a mock while claiming production acceptance.
