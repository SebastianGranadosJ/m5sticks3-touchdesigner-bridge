"""
S3Bridge - canal de control (puerto Controlport, por defecto 9002).

El stick, mientras no encuentra a TouchDesigner, manda cada segundo por
broadcast:   /s3/hello  <nombre> <ip> <puerto_del_stick> <version_fw>

Aqui le respondemos /s3/ctrl/hello <Dataport> a su IP. Desde ese momento el
stick manda los datos directo (unicast) a este PC, al puerto Dataport, donde
los recibe el OSC In CHOP 'oscin_data'.
"""

import time


def onReceiveOSC(dat, rowIndex, message, byteData, timeStamp, address, args, peer):
	if address != '/s3/hello':
		return

	bridge = parent.S3Bridge
	name = str(args[0]) if len(args) > 0 else ''
	stick_port = int(args[2]) if len(args) > 2 else 9001
	fw = str(args[3]) if len(args) > 3 else ''
	stick_ip = peer.address          # IP real de donde llego el paquete

	out = op('oscout_control')
	if out.par.address.eval() != stick_ip:
		out.par.address = stick_ip
	if out.par.port.eval() != stick_port:
		out.par.port = stick_port

	out.sendOSC('/s3/ctrl/hello', [int(bridge.par.Dataport)], useNonStandardTypes=False)

	bridge.par.Stickip.readOnly = False
	bridge.par.Stickname.readOnly = False
	bridge.par.Stickfw.readOnly = False
	bridge.par.Stickip = stick_ip
	bridge.par.Stickname = name
	bridge.par.Stickfw = fw
	bridge.par.Stickip.readOnly = True
	bridge.par.Stickname.readOnly = True
	bridge.par.Stickfw.readOnly = True

	bridge.store('lastHello', time.monotonic())
	return
