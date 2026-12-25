/* Logo of the service on each root, set as the custom icon that Nautilus stores for a folder. */
#pragma once
#include <gio/gio.h>
/* Loads the folders decorated by an earlier session and follows the icon theme. */
void logos_start(void);
/* Complete a{ss} mapping of roots to provider ids published by DriveSync. */
void logos_apply(GVariant *providers);
/* DriveSync left the bus: folders keep their logo. */
void logos_offline(void);
void logos_stop(void);
