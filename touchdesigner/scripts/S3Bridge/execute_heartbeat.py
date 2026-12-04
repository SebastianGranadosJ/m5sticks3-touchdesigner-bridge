"""
S3Bridge - latido y estado de conexion.

- Cada PING_INTERVAL segundos manda /s3/ctrl/ping al stick. Si el stick deja
  de recibirlo por 3 s, vuelve a buscar a TouchDesigner con /s3/hello.
- Revisa el canal 'seq' (contador de paquetes del stick) para saber si
  siguen llegando datos, y actualiza el parametro Connected.

Todo va por tiempo real (time.monotonic), no por numero de cuadro, para que
funcione igual aunque TouchDesigner baje de 60 fps o el timeline este en pausa.
"""

import time

PING_INTERVAL = 0.5   # segundos entre pings
CHECK_INTERVAL = 0.25 # segundos entre revisiones del estado
DATA_TIMEOUT = 2.0    # segundos sin datos nuevos = desconectado


def _set_readonly_par(par, value):
	if par.eval() != value:
		par.readOnly = False
		par.val = value
		par.readOnly = True


def onFrameStart(frame):
	bridge = parent.S3Bridge
	now = time.monotonic()

	if now - bridge.fetch('lastCheck', 0.0, search=False) < CHECK_INTERVAL:
		return
	bridge.store('lastCheck', now)

	seq_chan = op('null_raw').chan('seq')
	if seq_chan is not None:
		seq = int(seq_chan.eval())
		if seq != bridge.fetch('lastSeq', None, search=False):
			bridge.store('lastSeq', seq)
			bridge.store('lastData', now)

	alive = (now - bridge.fetch('lastData', 0.0, search=False)) < DATA_TIMEOUT
	_set_readonly_par(bridge.par.Connected, alive)

	if bridge.par.Stickip.eval() and now - bridge.fetch('lastPing', 0.0, search=False) >= PING_INTERVAL:
		bridge.store('lastPing', now)
		op('oscout_control').sendOSC('/s3/ctrl/ping', [1], useNonStandardTypes=False)
	return
