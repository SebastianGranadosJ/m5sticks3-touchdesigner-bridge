# Comandos de TouchDesigner al stick.
# Cada parámetro pulse de la página "Bridge" manda un mensaje OSC al stick
# (por oscout_control, cuya IP la fija el descubrimiento automático).

COMMANDS = {
	'Yawzero':      '/s3/ctrl/yaw/zero',       # la dirección actual pasa a ser yaw = 0
	'Miccalibrate': '/s3/ctrl/mic/calibrate',  # medir de nuevo el ruido del cuarto (2 s)
}

def onPulse(par):
	address = COMMANDS.get(par.name)
	if address is None:
		return
	if not parent.S3Bridge.par.Stickip.eval():
		debug('S3Bridge: todavia no hay stick conectado, no se envia', address)
		return
	op('oscout_control').sendOSC(address, [], useNonStandardTypes=False)
	return

def onValueChange(par, prev):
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
