"""
S3Bridge - control channel (Controlport, 9002 by default).

While the stick has not found TouchDesigner, it broadcasts every second:
    /s3/hello  <name> <ip> <stick_port> <fw_version>

Here we answer /s3/ctrl/hello <Dataport> to its IP. From then on the stick
sends its data straight (unicast) to this PC on Dataport, where the OSC In
CHOP 'oscin_data' receives it.
"""

import time


def onReceiveOSC(dat, rowIndex, message, byteData, timeStamp, address, args, peer):
	if address != '/s3/hello':
		return

	bridge = parent.S3Bridge
	name = str(args[0]) if len(args) > 0 else ''
	stick_port = int(args[2]) if len(args) > 2 else 9001
	fw = str(args[3]) if len(args) > 3 else ''
	stick_ip = peer.address          # actual IP the packet came from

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
