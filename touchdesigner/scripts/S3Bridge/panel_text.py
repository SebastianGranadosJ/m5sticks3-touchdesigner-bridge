# Textos del panel de S3Bridge. Los usan los Text TOP del panel con
# expresiones como  mod.panel_text.status()  (se evalúan cada cuadro).

def _v(name, default=0.0):
	"""Último valor de un canal de null_raw (o default si todavía no llegó)."""
	c = op('null_raw')[name]
	return c.eval() if c is not None else default

def connected():
	return bool(parent.S3Bridge.par.Connected.eval())

def status():
	b = parent.S3Bridge
	if connected():
		return 'Conectado  {}  {}'.format(b.par.Stickname.eval(), b.par.Stickip.eval())
	if b.par.Stickip.eval():
		return 'Sin datos de {}...'.format(b.par.Stickip.eval())
	return 'Buscando el stick...'

def status_color():
	"""(r, g, b) del texto de estado: verde conectado, naranja buscando."""
	return (0.3, 0.9, 0.4) if connected() else (1.0, 0.6, 0.15)

def info():
	if not connected():
		return ('Enciende el stick en la misma red Wi-Fi.\n'
				'Puertos: datos {}, control {}.'.format(
					parent.S3Bridge.par.Dataport.eval(), parent.S3Bridge.par.Controlport.eval()))
	bat = int(round(_v('sys/bat/level') * 100))
	if _v('sys/bat/charging'):
		bat_txt = '{} %  (cargando)'.format(bat)
	elif _v('sys/usb'):
		bat_txt = '{} %  (USB)'.format(bat)
	else:
		bat_txt = '{} %'.format(bat)
	mic = 'calibrando...' if _v('mic/calibrating') else '{:.0f} %'.format(_v('mic/level') * 100)
	lines = [
		'Bateria {}    Temp {:.0f} C'.format(bat_txt, _v('sys/temp')),
		'Wi-Fi {:.0f} dBm    Envio {:.0f} Hz'.format(_v('sys/rssi'), _v('sys/hz')),
		'Pausa max {:.0f} ms    Fallos de envio {:.0f}'.format(_v('sys/gap'), _v('sys/txerr')),
		'Pitch {:+4.0f}   Roll {:+4.0f}   Yaw {:4.0f}'.format(
			_v('orient/pitch'), _v('orient/roll'), (_v('orient/yaw') + 360) % 360),
		'Mic {}   Beats {:.0f}   Taps {:.0f}'.format(mic, _v('mic/beat'), _v('motion/tap')),
	]
	return '\n'.join(lines)
