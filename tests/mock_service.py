#!/usr/bin/env python3
"""Test-only session bus service. Stop it before starting a real producer."""
import os
import sys
from gi.repository import Gio, GLib

xml = """<node><interface name="com.rtosta.DriveSync.Files1">
<method name="GetSyncRoots"><arg type="t" direction="out"/><arg type="as" direction="out"/></method>
<method name="GetRootStates"><arg type="t" direction="out"/><arg type="a{ss}" direction="out"/></method>
<method name="GetRootProviders"><arg type="t" direction="out"/><arg type="a{ss}" direction="out"/></method>
<method name="OpenRoot"><arg type="s" direction="in"/><arg type="s" direction="in"/></method>
<signal name="RootStatesChanged"><arg type="t"/><arg type="a{ss}"/></signal>
<signal name="SyncRootsChanged"><arg type="t"/><arg type="as"/></signal>
</interface></node>"""
roots = [os.path.abspath(p) for p in sys.argv[1:]]
loop = GLib.MainLoop()
def call(connection, sender, path, interface, method, params, invocation):
    if method == "GetRootStates":
        states = ["synced", "pending", "attention"]
        invocation.return_value(GLib.Variant("(ta{ss})", (1, {p: states[i % 3] for i, p in enumerate(roots)})))
    elif method == "GetRootProviders":
        providers = ["google", "dropbox", "onedrive"]
        invocation.return_value(GLib.Variant("(ta{ss})", (1, {p: providers[i % 3] for i, p in enumerate(roots)})))
    elif method == "OpenRoot":
        invocation.return_value(None)
    else:
        invocation.return_value(GLib.Variant("(tas)", (1, roots)))
def acquired(connection, name):
    connection.register_object("/com/rtosta/DriveSync/Files",
        Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0], call, None, None)
def lost(connection, name):
    loop.quit()
Gio.bus_own_name(Gio.BusType.SESSION, "com.rtosta.DriveSync.Desktop",
    Gio.BusNameOwnerFlags.NONE, acquired, None, lost)
loop.run()
