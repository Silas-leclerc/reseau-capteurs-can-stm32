"""Reception CAN uniquement: aucune commande moteur ou capteur envoyee."""
import argparse, collections, json, sys, time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ihm'))
from protocol import decode

def main():
    import can
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--interface',default='pcan' if sys.platform=='win32' else 'socketcan')
    parser.add_argument('--channel',default='PCAN_USBBUS1' if sys.platform=='win32' else 'can0')
    parser.add_argument('--seconds',type=float,default=10)
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    if not 0<args.seconds<=300:parser.error('--seconds doit etre entre 0 et 300')
    report=dict(interface=args.interface,channel=args.channel,bitrate=500000,
                commands_sent=0,measurements={},error_notifications=[],rejected=0)
    counts=collections.Counter();bus=None
    try:
        bus=can.Bus(interface=args.interface,channel=args.channel,bitrate=500000,receive_own_messages=False)
        deadline=time.monotonic()+args.seconds
        while time.monotonic()<deadline:
            message=bus.recv(min(.2,max(0,deadline-time.monotonic())))
            if message is None:continue
            if message.is_error_frame:
                error=dict(code=hex(message.arbitration_id),data=bytes(message.data).hex())
                report['error_notifications'].append(error)
                continue
            if message.is_extended_id or message.is_remote_frame:continue
            try:decoded=decode(message.arbitration_id,message.data)
            except ValueError:report['rejected']+=1;continue
            if decoded is not None:counts[decoded['board']]+=1
        report['measurements']=dict(counts)
    except Exception as exc:report['connection_error']=str(exc)
    finally:
        if bus is not None:bus.shutdown()
    report['three_boards_received']=all(counts[name] for name in ('motor','env','imu'))
    print(json.dumps(report,indent=2,ensure_ascii=False))
    if args.output:args.output.write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf-8')
    return 0 if report['three_boards_received'] and not report['error_notifications'] and 'connection_error' not in report else 2

if __name__=='__main__':sys.exit(main())
