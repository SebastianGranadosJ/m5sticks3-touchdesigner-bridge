# Parameters on S3Bridge's "Bridge" page.
# - Yawzero / Miccalibrate: send an OSC command to the stick (through
#   oscout_control, whose IP is set by auto-discovery).
# - Demo: turns the built-in demo on or off. When off, TD does not cook it (zero cost).
# - Showdemo: turns the demo on and opens out_demo in a window.

COMMANDS = {
	'Yawzero':      '/s3/ctrl/yaw/zero',       # the current heading becomes yaw = 0
	'Miccalibrate': '/s3/ctrl/mic/calibrate',  # re-measure the room noise (2 s)
}

def setDemo(on):
	# (opviewer_demo stops drawing by itself: its opviewer par has an expression on Demo)
	op('demo').allowCooking = bool(on)

def onPulse(par):
	if par.name == 'Showdemo':
		parent.S3Bridge.par.Demo = True
		setDemo(True)
		op('out_demo').openViewer()
		return
	address = COMMANDS.get(par.name)
	if address is None:
		return
	if not parent.S3Bridge.par.Stickip.eval():
		debug('S3Bridge: no stick connected yet, not sending', address)
		return
	locked = op('null_raw')['sys/locked']
	if locked is not None and locked.eval():
		debug('S3Bridge: recalibration is locked on the stick (hold KEY1 + KEY2 to unlock), ignored', address)
		return
	op('oscout_control').sendOSC(address, [], useNonStandardTypes=False)
	return

def onValueChange(par, prev):
	if par.name == 'Demo':
		setDemo(par.eval())
	return

def onValuesChanged(changes):
	return

def onExpressionChange(par, val, prev):
	return

def onExportChange(par, val, prev):
	return

def onEnableChange(par, val, prev):
	return

def onModeChange(par, val, prev):
	return
