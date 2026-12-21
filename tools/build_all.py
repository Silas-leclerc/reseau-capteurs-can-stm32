"""Compile les trois projets avec STM32CubeIDE/GNU ARM; aucun flash automatique."""
from pathlib import Path
import argparse, shutil, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
def compiler():
    found=shutil.which('arm-none-eabi-gcc')
    if found: return Path(found)
    for base in [Path('C:/ST'),Path('/Applications/STM32CubeIDE.app')]:
        if base.exists():
            matches=list(base.rglob('arm-none-eabi-gcc.exe' if sys.platform=='win32' else 'arm-none-eabi-gcc'))
            if matches:return matches[0]
    raise SystemExit('Compilateur ARM absent: installer STM32CubeIDE ou definir PATH.')
def build(board,gcc):
    workspace=ROOT/'Workspaces'/('Workspace_'+board);project=workspace/(board+'_rescapt');out=workspace/'Firmware';out.mkdir(parents=True,exist_ok=True)
    incs=['inc','src/vl6180x','Utilities/STM32F1xx_Nucleo','CMSIS/device','CMSIS/core','HAL_Driver/Inc','HAL_Driver/Inc/Legacy']
    flags=[str(gcc),'-mcpu=cortex-m3','-mthumb','-mfloat-abi=soft','-std=gnu11','-DSTM32F103xB','-DUSE_HAL_DRIVER','-DNUCLEO_F103RB','-fcommon','-ffunction-sections','-fdata-sections','-Os','-g','-Wall']
    flags += ['-I'+str(project/i) for i in incs]
    sources=sorted((project/'src').rglob('*.c'))+sorted((project/'Utilities').rglob('*.c'))
    sources += [f for f in sorted((project/'HAL_Driver/Src').glob('*.c')) if '_template' not in f.name]
    sources += sorted((project/'startup').glob('*.s'))
    objects=[];logs=[]
    strict={'main.c','madgwick.c','motor_control.c','env_sensors.c','mpu9250_can.c','mpu9250_can_codec.c'}
    for i,source in enumerate(sources):
        obj=out/f'{i}.o';objects.append(str(obj))
        cmd=flags+(['-Werror'] if source.name in strict else ['-Wno-error=implicit-function-declaration','-Wno-error=incompatible-pointer-types'])
        result=subprocess.run(cmd+['-c',str(source),'-o',str(obj)],capture_output=True,text=True)
        logs.append(str(source.relative_to(project))+'\n'+result.stderr)
        if result.returncode:
            (out/'build.log').write_text('\n'.join(logs));raise SystemExit(result.stderr)
    elf=out/'rescapt.elf'
    result=subprocess.run([str(gcc),'-mcpu=cortex-m3','-mthumb','-mfloat-abi=soft','-o',str(elf),*objects,
        '-T'+str(project/'LinkerScript.ld'),'--specs=nosys.specs','--specs=nano.specs','-Wl,--gc-sections',
        '-Wl,-Map='+str(out/'rescapt.map'),'-Wl,--start-group','-lc','-lm','-Wl,--end-group'],capture_output=True,text=True)
    logs.append(result.stderr);(out/'build.log').write_text('\n'.join(logs))
    if result.returncode:raise SystemExit(result.stderr)
    suffix='.exe' if gcc.suffix=='.exe' else ''
    subprocess.run([str(gcc.with_name('arm-none-eabi-objcopy'+suffix)),'-O','binary',str(elf),str(out/'rescapt.bin')],check=True)
    subprocess.run([str(gcc.with_name('arm-none-eabi-size'+suffix)),str(elf)],check=True)
    print(board,'compilation et lien OK',flush=True)
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--board',choices=['Carte1','Carte2','Carte3','all'],default='all');args=parser.parse_args()
    gcc=compiler()
    for board in (['Carte1','Carte2','Carte3'] if args.board=='all' else [args.board]):build(board,gcc)
