"""
Export S3Bridge as a standalone S3Bridge.tox, next to bridge.toe.

How to run: in bridge.toe, right-click this DAT (export_tox) > Run Script.

In bridge.toe the S3Bridge scripts are synced to files under scripts/ so they
can be edited and versioned. A .tox dropped into someone else's project would
not find those files, so the export embeds the code instead: it turns file
sync off, saves the .tox, then turns sync back on. It also clears the stick
info (IP, name, firmware) and the runtime state kept in storage (timers,
last packet seen) so the .tox starts clean, and restores both after.
"""

import os

bridge = op('S3Bridge')
out_path = os.path.join(project.folder, 'S3Bridge.tox')

STICK_PARS = {'Stickip': '', 'Stickname': '', 'Stickfw': '', 'Connected': False}


def _set(par, value):
	ro = par.readOnly
	par.readOnly = False
	par.val = value
	par.readOnly = ro


synced = [d for d in bridge.findChildren(type=DAT)
		  if hasattr(d.par, 'syncfile') and d.par.syncfile.eval()]
files = {d: d.par.file.eval() for d in synced}
live = {name: getattr(bridge.par, name).eval() for name in STICK_PARS}
state = {k: bridge.storage[k] for k in bridge.storage}

try:
	for d in synced:
		d.par.syncfile = False
		d.par.file = ''
	for name, value in STICK_PARS.items():
		_set(getattr(bridge.par, name), value)
	bridge.unstore('*')
	bridge.save(out_path)
finally:
	for d, path in files.items():
		d.par.file = path
		d.par.syncfile = True
	for name, value in live.items():
		_set(getattr(bridge.par, name), value)
	for k, v in state.items():
		bridge.store(k, v)

print('S3Bridge exported to', out_path, '({} scripts embedded)'.format(len(synced)))
