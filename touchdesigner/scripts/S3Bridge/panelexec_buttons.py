# S3Bridge panel buttons: each one pulses the matching parameter on the
# "Bridge" page (so the panel and the parameters do exactly the same thing).

BUTTONS = {
	'btn_yawzero': 'Yawzero',
	'btn_miccal':  'Miccalibrate',
	'btn_demo':    'Showdemo',      # turns the demo on and opens it in a window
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
