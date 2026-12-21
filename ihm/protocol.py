"""Contrat CAN commun du projet. Entiers little-endian, CAN standard 500 kbit/s."""
import math
import struct
import time
from dataclasses import dataclass

MOTOR_COMMAND=0x001
IMU_DATA=0x002
ENV_DATA=0x003
VL_COMMAND=0x004
MOTOR_DATA=0x010

def motor_command(mode, threshold=10.0, velocity=140):
    if mode not in (0,1,2) or not math.isfinite(threshold) or not 1<=threshold<=100:
        raise ValueError('Mode ou seuil moteur invalide')
    if not isinstance(velocity,int) or not 0<=velocity<=200:
        raise ValueError('Vitesse moteur hors limites')
    return MOTOR_COMMAND, struct.pack('<BBHHH',mode,1,round(threshold*10),velocity,0)

def vl_command(mode):
    if mode not in (0,1): raise ValueError('Mode VL6180X invalide')
    return VL_COMMAND,bytes([mode])

def decode(identifier, data):
    data=bytes(data)
    if identifier not in (IMU_DATA,ENV_DATA,MOTOR_DATA): return None
    if len(data)!=8: raise ValueError('Trame de mesure: DLC doit etre 8')
    if identifier==IMU_DATA:
        seq,flags,x,y,z=struct.unpack('<BBhhh',data)
        kind,status=flags>>4,flags&15
        if kind not in (1,2,3): raise ValueError('Type IMU inconnu')
        unit,step={1:('g',.001),2:('rad/s',math.pi/1800),3:('deg',.01)}[kind]
        return dict(board='imu',kind=kind,sequence=seq,status=status,unit=unit,
                    values=tuple(v*step for v in (x,y,z)) if status==0 else None)
    if identifier==ENV_DATA:
        humidity,pressure,temperature,value,flags=struct.unpack('<BHhHB',data)
        if flags&~7:raise ValueError('Drapeaux environnement inconnus')
        env_valid=not(flags&2) and humidity<=100 and pressure!=65535 and temperature!=-32768
        vl_valid=not(flags&4) and value!=65535
        return dict(board='env',mode=flags&1,status=0 if env_valid else 1,
                    humidity=humidity if env_valid else None,
                    pressure=pressure if env_valid else None,
                    temperature=temperature*.1 if env_valid else None,
                    vl=value if vl_valid else None)
    seq,mode,wind,running,version,threshold=struct.unpack('<BBHBBH',data)
    if version!=1 or mode>2 or running>1:raise ValueError('Trame moteur invalide')
    return dict(board='motor',sequence=seq,mode=mode,wind=wind*.1,
                running=bool(running),threshold=threshold*.1,status=0)

@dataclass
class Sample:
    value: object
    timestamp: float
    valid: bool=True

class State:
    def __init__(self):
        self.samples={}; self.boards={};self.frames=0;self.errors=0
    def feed(self,identifier,data,now=None):
        now=time.monotonic() if now is None else now
        message=decode(identifier,data)
        if message is None:return None
        self.frames+=1;self.boards[message['board']]=now
        def put(key,value):self.samples[key]=Sample(value,now,value is not None)
        if message['board']=='imu':
            put({1:'accel',2:'gyro',3:'attitude'}[message['kind']],message['values'])
        elif message['board']=='env':
            for key in ('humidity','pressure','temperature'):put(key,message[key])
            put('distance' if message['mode'] else 'light',message['vl'])
            put('vl_mode',message['mode'])
        else:
            for key in ('wind','running','mode','threshold'):put(key,message[key])
        return message
    def fresh(self,key,now=None):
        now=time.monotonic() if now is None else now
        sample=self.samples.get(key)
        # Le VL est multiplexe: chaque mode est rafraichi toutes les ~10 secondes.
        ttl=12 if key in ('light','distance') else (1 if key in ('accel','gyro','attitude') else 3)
        return bool(sample and sample.valid and now-sample.timestamp<=ttl)

class DemoBus:
    """Simulateur hors materiel, commandes encodees et mesures decodees identiques au CAN reel."""
    def __init__(self):
        self.started=time.monotonic();self.next=0;self.queue=[];self.seq=0
        self.mode=0;self.vl_mode=0;self.threshold=100;self.velocity=140;self.running=False
        self.last_command=self.started
    def send_frame(self,identifier,data):
        if identifier==MOTOR_COMMAND:
            mode,version,t,v,_=struct.unpack('<BBHHH',bytes(data))
            if version==1 and mode<=2 and 10<=t<=1000 and v<=200:
                self.mode,self.threshold,self.velocity=mode,t,v;self.last_command=time.monotonic()
        elif identifier==VL_COMMAND and len(data)==1 and data[0]<=1:self.vl_mode=data[0]
    def recv_frame(self):
        now=time.monotonic();t=now-self.started
        if now>=self.next:
            self.next=now+.05;self.seq=(self.seq+1)&255
            wind=round((12+7*math.sin(t/4))*10)
            if now-self.last_command>3:self.mode=0
            if self.mode!=2:self.running=self.mode==1
            elif wind>self.threshold:self.running=True
            elif wind+10<=self.threshold:self.running=False
            self.queue.extend([
                (IMU_DATA,struct.pack('<BBhhh',self.seq,0x10,0,round(250*math.sin(t)),1000)),
                (IMU_DATA,struct.pack('<BBhhh',self.seq,0x20,round(200*math.cos(t)),0,100)),
                (IMU_DATA,struct.pack('<BBhhh',self.seq,0x30,round(1800*math.sin(t)),round(1200*math.sin(t/2)),round(4500*math.sin(t/3))))])
            # Les cartes 1/2 publient a 1 Hz, pas a la cadence IMU.
            if self.seq%20==0:
                value=round(160+40*math.sin(t)) if self.vl_mode else round(500+300*math.sin(t/2))
                self.queue.extend([(ENV_DATA,struct.pack('<BHhHB',55,1013,225,value,self.vl_mode)),
                    (MOTOR_DATA,struct.pack('<BBHBBH',self.seq,self.mode,wind,self.running,1,self.threshold))])
        return self.queue.pop(0) if self.queue else None
    def shutdown(self):pass
