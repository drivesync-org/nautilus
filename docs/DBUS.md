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

State tokens: synced, pending, attention. Unknown or missing state is attention.
Inactive is derived from bus name absence, not a producer token. Closing a window
does not imply inactivity. Revisions are monotonic independently for each stream
within one owner lifetime. Signals must contain complete snapshots. Root paths must
match exactly across streams. The extension never activates the service for queries.
OpenRoot is a user action; desktop application launch is also attempted as fallback.
The legacy root-only producer remains usable but cannot confirm synchronization.
Root paths (not states) are cached privately in the user cache directory; a successful
empty root snapshot clears the cache. No descendants are classified in this version.

## Manual smoke test

Run tests/mock_service.py with three existing absolute directory paths on a session
without DriveSync running. Inspect the three emblems and context menus in Nautilus.
Stop the mock and check inactive emblems; restart Nautilus and check cached roots.
Restart the mock with a different root list and check removal of old emblems.
