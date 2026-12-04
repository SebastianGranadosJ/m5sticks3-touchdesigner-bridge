# S3Bridge panel texts. The panel's Text TOPs use them through expressions
# such as  mod.panel_text.status()  (evaluated every frame).

def _v(name, default=0.0):
	"""Latest value of a null_raw channel (or default if it has not arrived yet)."""
	c = op('null_raw')[name]
	return c.eval() if c is not None else default

def connected():
	return bool(parent.S3Bridge.par.Connected.eval())

def status():
	b = parent.S3Bridge
	if connected():
		return 'Connected  {}  {}'.format(b.par.Stickname.eval(), b.par.Stickip.eval())
	if b.par.Stickip.eval():
		return 'No data from {}...'.format(b.par.Stickip.eval())
	return 'Looking for the stick...'

def status_color():
	"""(r, g, b) of the status text: green when connected, orange while searching."""
	return (0.3, 0.9, 0.4) if connected() else (1.0, 0.6, 0.15)

def info():
	if not connected():
		return ('Turn on the stick on the same Wi-Fi network.\n'
				'Ports: data {}, control {}.'.format(
					parent.S3Bridge.par.Dataport.eval(), parent.S3Bridge.par.Controlport.eval()))
	bat = int(round(_v('sys/bat/level') * 100))
	if _v('sys/bat/charging'):
		bat_txt = '{} %  (charging)'.format(bat)
	elif _v('sys/usb'):
		bat_txt = '{} %  (USB)'.format(bat)
	else:
		bat_txt = '{} %'.format(bat)
	mic = 'calibrating...' if _v('mic/calibrating') else '{:.0f} %'.format(_v('mic/level') * 100)
	lock = '   [calibration LOCKED]' if _v('sys/locked') else ''
	lines = [
		'Battery {}    Temp {:.0f} C'.format(bat_txt, _v('sys/temp')),
		'Wi-Fi {:.0f} dBm    Send {:.0f} Hz'.format(_v('sys/rssi'), _v('sys/hz')),
		'Max gap {:.0f} ms    Send errors {:.0f}'.format(_v('sys/gap'), _v('sys/txerr')),
		'Pitch {:+4.0f}   Roll {:+4.0f}   Yaw {:4.0f}{}'.format(
			_v('orient/pitch'), _v('orient/roll'), (_v('orient/yaw') + 360) % 360, lock),
		'Mic {}   Beats {:.0f}   Taps {:.0f}'.format(mic, _v('mic/beat'), _v('motion/tap')),
	]
	return '\n'.join(lines)
