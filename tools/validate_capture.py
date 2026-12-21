"""Controle d'une capture IHM des trois cartes, sans attribuer une note."""
from pathlib import Path
import sys,json,argparse,statistics
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ihm'))
from protocol import decode
def validate(path):
    streams={};commands={};invalid=0;errors=0;demo=False;vl_modes=set();motor_modes=set()
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        if not line.strip():continue
        try:
            row=json.loads(line);identifier=row['id'];data=bytes.fromhex(row['hex']);demo|=bool(row.get('demo'))
            if row.get('direction','rx')=='tx':
                commands[hex(identifier)]=commands.get(hex(identifier),0)+1;continue
            m=decode(identifier,data)
            if m is None:continue
            key=m['board']+(':'+str(m['kind']) if m['board']=='imu' else '')
            item=streams.setdefault(key,dict(times=[],valid=0,count=0))
            item['count']+=1;item['times'].append(row['time'])
            valid=m['status']==0 and (m['board']!='env' or m['vl'] is not None)
            item['valid']+=valid;invalid+=not valid
            if m['board']=='env':vl_modes.add(m['mode'])
            if m['board']=='motor':motor_modes.add(m['mode'])
        except (ValueError,KeyError,TypeError):errors+=1
    for item in streams.values():
        ts=item.pop('times');periods=[b-a for a,b in zip(ts,ts[1:])]
        item['mean_period_ms']=round(statistics.mean(periods)*1000,2) if periods else None
    required={'motor','env','imu:1','imu:2','imu:3'}
    complete=required<=streams.keys() and all(streams[k]['valid']>0 for k in required)
    return dict(demo=demo,all_streams_valid=complete,streams=streams,invalid_frames=invalid,malformed_frames=errors,
                transmitted_commands=commands,vl_modes_seen=sorted(vl_modes),motor_modes_seen=sorted(motor_modes),
                hardware_proof=complete and not demo and errors==0 and invalid==0
                    and all(streams[k]['valid']>=20 for k in required)
                    and {'0x1','0x4'}<=commands.keys(),
                limitation='Une capture ne certifie ni la calibration, ni la rotation mecanique, ni la note.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('capture');p.add_argument('--output');a=p.parse_args()
    result=validate(a.capture);text=json.dumps(result,indent=2,ensure_ascii=False);print(text)
    if a.output:Path(a.output).write_text(text+'\n',encoding='utf-8')
    sys.exit(0 if result['hardware_proof'] else 2)
