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

## Manual smoke test

Run tests/mock_service.py with three existing absolute directory paths on a session
without DriveSync running. Inspect the three emblems and context menus in Nautilus.
Stop the mock and check inactive emblems; restart Nautilus and check cached roots.
Restart the mock with a different root list and check removal of old emblems.

## Compatibility and failure isolation

Root discovery and state discovery are independent optional capabilities. A confirmed root without a recognized state retains the generic emblem and Open DriveSync action. Unconfirmed roots while the service is present have no state emblem. Cached roots retain the inactive emblem when the service is absent. Only an explicit `attention` state produces the attention emblem. Missing methods, invalid replies, timeouts and launch failures are handled silently. OpenRoot failure falls back to launching the desktop application; stale replies are ignored. No synchronous D-Bus queries are performed by Nautilus callbacks.

`Files1.GetFileStates(as paths) -> a(sssd)` returns requested absolute local paths,
Engine item state, content availability and transfer fraction (`-1` when unknown).
Requests are bounded to 256 paths. The adapter batches asynchronous requests and
refreshes visible entries; no filesystem operation or synchronization decision is
performed by the extension. A `remote-only` item can also be `synced`. The optional
DriveSync column displays current transfer progress. Column visibility is not an
active progress-capability acknowledgement, so the application retains native
activation notifications.

Root `checking` is neutral, `syncing` indicates running mutations, `synced` indicates healthy idle operation, `pending` indicates intervention, and `attention` indicates a concrete problem. Unknown states retain the generic management emblem. Omitted paths in complete file replies clear previously cached file status.

For transport acceptance against the installed production Flatpak, run `make
live-test`, quit DriveSync normally, then start it within 60 seconds. The observer
requires initial connection, cleared live state on owner loss and reconnection.
It uses the actual asynchronous adapter but stubs Nautilus file-info lookup;
visual emblems and menus still require a real Nautilus session. It prints counts,
never paths. Do not run it against a mock while claiming production acceptance.
