"""Transports: python-can PCAN Windows / SocketCAN Linux, MacCAN macOS."""
import ctypes as C
import sys
from pathlib import Path
from protocol import DemoBus

class PythonCanBus:
    def __init__(self,interface,channel):
        import can
        self.can=can
        self.bus=can.Bus(interface=interface,channel=channel,bitrate=500000,
                         receive_own_messages=False)
    def send_frame(self,identifier,data):
        self.bus.send(self.can.Message(arbitration_id=identifier,data=data,is_extended_id=False),timeout=.1)
    def recv_frame(self):
        # Une trame ignoree ne signifie pas que la file de reception est vide.
        for _ in range(200):
            m=self.bus.recv(0)
            if m is None:return None
            if m.is_error_frame:
                raise RuntimeError('Erreur physique du bus CAN '
                    f'(code 0x{m.arbitration_id:X}, details {bytes(m.data).hex()}). '
                    'Verifier alimentation, cablage H/L, terminaisons et debit 500 kbit/s.')
            if m.is_extended_id or m.is_remote_frame:continue
            return m.arbitration_id,bytes(m.data)
        return None
    def shutdown(self):self.bus.shutdown()

class MacBus:
    class Message(C.Structure):
        _fields_=[('ID',C.c_uint32),('MSGTYPE',C.c_uint8),('LEN',C.c_uint8),('DATA',C.c_uint8*8)]
    class Timestamp(C.Structure):
        _fields_=[('millis',C.c_uint32),('overflow',C.c_uint16),('micros',C.c_uint16)]
    def __init__(self,channel):
        library=Path(__file__).resolve().parent/'vendor/PCBUSB/libPCBUSB.0.13.dylib'
        self.lib=C.CDLL(str(library));self.channel=int(channel,0)
        self.lib.CAN_Initialize.argtypes=[C.c_uint16,C.c_uint16,C.c_uint8,C.c_uint32,C.c_uint16]
        self.lib.CAN_Initialize.restype=C.c_uint32
        self.lib.CAN_Uninitialize.argtypes=[C.c_uint16];self.lib.CAN_Uninitialize.restype=C.c_uint32
        self.lib.CAN_Read.argtypes=[C.c_uint16,C.POINTER(self.Message),C.POINTER(self.Timestamp)]
        self.lib.CAN_Read.restype=C.c_uint32
        self.lib.CAN_Write.argtypes=[C.c_uint16,C.POINTER(self.Message)];self.lib.CAN_Write.restype=C.c_uint32
        error=self.lib.CAN_Initialize(self.channel,0x001C,0,0,0)
        if error:raise RuntimeError(f'PCAN init: 0x{error:X}')
    def send_frame(self,identifier,data):
        m=self.Message();m.ID=identifier;m.MSGTYPE=0;m.LEN=len(data)
        for i,v in enumerate(data):m.DATA[i]=v
        error=self.lib.CAN_Write(self.channel,C.byref(m))
        if error:raise RuntimeError(f'PCAN TX: 0x{error:X}')
    def recv_frame(self):
        m=self.Message();stamp=self.Timestamp();error=self.lib.CAN_Read(self.channel,C.byref(m),C.byref(stamp))
        if error==0x20:return None
        if error:raise RuntimeError(f'PCAN RX: 0x{error:X}')
        if m.MSGTYPE or m.LEN>8:return None
        return m.ID,bytes(m.DATA[:m.LEN])
    def shutdown(self):self.lib.CAN_Uninitialize(self.channel)

def open_bus(interface,channel):
    if interface=='demo':return DemoBus()
    if interface=='maccan':return MacBus(channel)
    return PythonCanBus(interface,channel)
