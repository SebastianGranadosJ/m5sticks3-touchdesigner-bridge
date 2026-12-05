"""
S3Bridge - heartbeat and connection state.

- Every PING_INTERVAL seconds it sends /s3/ctrl/ping to the stick. If the
  stick stops receiving it for 3 s, it goes back to looking for TouchDesigner
  with /s3/hello.
- Watches the 'seq' channel (the stick's packet counter) to tell whether data
  is still arriving, and updates the Connected parameter.

Everything runs on real time (time.monotonic), not frame numbers, so it works
the same even if TouchDesigner drops below 60 fps or the timeline is paused.
"""

import time

PING_INTERVAL = 0.5   # seconds between pings
CHECK_INTERVAL = 0.25 # seconds between state checks
DATA_TIMEOUT = 2.0    # seconds without new data = disconnected


def _set_readonly_par(par, value):
	if par.eval() != value:
		par.readOnly = False
		par.val = value
		par.readOnly = True


def _since(bridge, key, now):
	"""Seconds since the time stored under key. Times are stored in the
	component (and saved with the .toe), but time.monotonic() starts over when
	TouchDesigner restarts: a stored time in the future is stale, so it counts
	as long ago."""
	elapsed = now - bridge.fetch(key, 0.0, search=False)
	return elapsed if elapsed >= 0 else float('inf')


def onFrameStart(frame):
	bridge = parent.S3Bridge
	now = time.monotonic()

	if _since(bridge, 'lastCheck', now) < CHECK_INTERVAL:
		return
	bridge.store('lastCheck', now)

	seq_chan = op('null_raw').chan('seq')
	if seq_chan is not None:
		seq = int(seq_chan.eval())
		if seq != bridge.fetch('lastSeq', None, search=False):
			bridge.store('lastSeq', seq)
			bridge.store('lastData', now)

	alive = _since(bridge, 'lastData', now) < DATA_TIMEOUT
	_set_readonly_par(bridge.par.Connected, alive)

	if bridge.par.Stickip.eval() and _since(bridge, 'lastPing', now) >= PING_INTERVAL:
		bridge.store('lastPing', now)
		op('oscout_control').sendOSC('/s3/ctrl/ping', [1], useNonStandardTypes=False)
	return
