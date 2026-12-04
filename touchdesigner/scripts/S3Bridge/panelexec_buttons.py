# Botones del panel de S3Bridge: cada uno pulsa el parámetro equivalente de
# la página "Bridge" (así el panel y los parámetros hacen exactamente lo mismo).

BUTTONS = {
	'btn_yawzero': 'Yawzero',
	'btn_miccal':  'Miccalibrate',
}

def onOffToOn(panelValue):
	parName = BUTTONS.get(panelValue.owner.name)
	if parName:
		getattr(parent.S3Bridge.par, parName).pulse()
	return

def whileOn(panelValue):
	return

def onOnToOff(panelValue):
	return

def whileOff(panelValue):
	return

def onValueChange(panelValue, prev):
	return
