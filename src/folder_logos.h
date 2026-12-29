/* Logo of the service on each root, set as the custom icon that Nautilus stores for a folder. */
#pragma once
#include <gio/gio.h>
/* Loads the folders decorated by an earlier session and follows the icon theme. */
void logos_start(void);
/* Complete a{ss} mapping of roots to provider ids published by DriveSync. */
void logos_apply(GVariant *providers);
/* DriveSync left the bus: folders keep their logo while they are still connected. */
void logos_offline(void);
/* Takes the logo from folders that were disconnected. Only used while DriveSync is not running. */
void logos_check(void);
/* Whether DriveSync still keeps its record in a folder. A folder that cannot be read counts as
   connected. Blocks on file access: call it from a worker thread. */
gboolean logos_connected(const gchar *path);
void logos_stop(void);
