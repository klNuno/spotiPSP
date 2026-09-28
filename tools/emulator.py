"""Run a private, muted PPSSPP instance on a hidden Windows desktop."""
import argparse, base64, ctypes as C, json, os, shutil, subprocess, time
from contextlib import closing
from ctypes import wintypes as W
from pathlib import Path

ROOT=Path(os.environ.get('PPSSPP_ROOT',Path(__file__).resolve().parents[1]/'build/ppsspp'))
STATE=ROOT/'harness.json'
def request(event,**values):
    import websocket
    with closing(websocket.create_connection('ws://127.0.0.1:2139/debugger',subprotocols=['debugger.ppsspp.org'],timeout=15)) as ws:
        ws.send(json.dumps(dict(event=event,ticket='command',**values)))
        while True:
            obj=json.loads(ws.recv())
            if obj.get('ticket')=='command' or (event in ['cpu.stepping','cpu.resume'] and obj.get('event')==event):
                if obj.get('event')=='error': raise RuntimeError(obj)
                return obj

def capture_framebuffer(path):
    from PIL import Image, ImageStat
    if not STATE.exists():
        raise RuntimeError('No private emulator is running')
    # A hidden desktop has no host output surface. Freeze the PSP CPU and
    # inspect both raw buffers; the in-progress back buffer can be incomplete.
    frames=[]
    # Give a newly delivered UI result time to reach a complete frame. Sampling
    # three swaps also handles a CPU stop between draw-list submission and flip.
    for attempt in range(3):
        time.sleep(.03)
        request('cpu.stepping')
        try:
            for index in range(2):
                reply=request('memory.read',address=0x04000000+index*512*272*4,size=512*272*4)
                pixels=base64.b64decode(reply['base64'])
                frame=Image.frombytes('RGBA',(512,272),pixels).convert('RGB').crop((0,0,480,272))
                frames.append(frame)
        finally:
            request('cpu.resume')
    # This app clears to black before drawing. Prefer the completed frame
    # over the buffer that has only received part of the current draw list.
    chosen=max(range(len(frames)),key=lambda i:sum(ImageStat.Stat(frames[i]).sum))
    frames[chosen].save(path)
    return chosen%2

def launch(eboot):
    if STATE.exists():
        raise RuntimeError('Harness state exists; stop the previous instance first')
    app=ROOT/'memstick/PSP/GAME/spotiPSP'; app.mkdir(parents=True,exist_ok=True)
    for name in ['state.json','state.tmp','command.json','command.tmp','screen.ppm']:
        (app/name).unlink(missing_ok=True)
    shutil.copy2(eboot,app/'EBOOT.PBP')
    assets=Path(__file__).resolve().parents[1]/'assets'
    shutil.copytree(assets,app/'assets',dirs_exist_ok=True)
    system=ROOT/'memstick/PSP/SYSTEM'; system.mkdir(parents=True,exist_ok=True)
    (ROOT/'installed.txt').write_text(str(ROOT/'memstick'))
    (system/'ppsspp.ini').write_text('''[General]
FirstRun = False
AutoRun = True
Enable Logging = True
RemoteDebuggerOnStartup = True
RemoteDebuggerLocal = True
RemoteISOPort = 2139
PauseWhenMinimized = False
CheckForNewVersion = False
[Sound]
Enable = True
GameVolume = 0
UIVolume = 0
[Graphics]
GraphicsBackend = 2
SoftwareRenderer = True
SoftwareRendererJit = False
MultiThreading = False
InternalResolution = 1
FrameSkip = 0
VSyncInterval = False
[SystemParam]
PSPModel = 1
PSPFirmwareVersion = 661
[Network]
EnableWlan = True
InfrastructureAutoDNS = False
PrimaryDNSServer = 1.1.1.1
''')
    class SI(C.Structure):
        _fields_=[('cb',W.DWORD),('reserved',W.LPWSTR),('desktop',W.LPWSTR),('title',W.LPWSTR)]+[(n,W.DWORD) for n in ['x','y','w','h','xc','yc','fill','flags']]+[('show',W.WORD),('cbres',W.WORD),('res',C.c_void_p),('stdin',W.HANDLE),('stdout',W.HANDLE),('stderr',W.HANDLE)]
    class PI(C.Structure):
        _fields_=[('process',W.HANDLE),('thread',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
    user=C.WinDLL('user32',use_last_error=True); kernel=C.WinDLL('kernel32',use_last_error=True)
    user.CreateDesktopW.restype=W.HANDLE
    user.CreateDesktopW.argtypes=[W.LPCWSTR,C.c_void_p,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]
    kernel.CreateProcessW.argtypes=[W.LPCWSTR,W.LPWSTR,C.c_void_p,C.c_void_p,W.BOOL,W.DWORD,C.c_void_p,W.LPCWSTR,C.POINTER(SI),C.POINTER(PI)]
    kernel.SetProcessAffinityMask.argtypes=[W.HANDLE,C.c_size_t]
    kernel.ResumeThread.argtypes=[W.HANDLE]
    kernel.CloseHandle.argtypes=[W.HANDLE]
    desk=user.CreateDesktopW('spotipsp-harness',None,None,0,0x10000000,None)
    if not desk: raise C.WinError(C.get_last_error())
    si=SI(); si.cb=C.sizeof(si); si.desktop='spotipsp-harness'; si.flags=1; si.show=4
    pi=PI(); exe=ROOT/'PPSSPPWindows64.exe'
    args=C.create_unicode_buffer(f'"{exe}" --windowed "{app / "EBOOT.PBP"}"')
    if not kernel.CreateProcessW(str(exe),args,None,None,False,0x08004004,None,str(ROOT),C.byref(si),C.byref(pi)):
        raise C.WinError(C.get_last_error())
    cores=os.cpu_count() or 1
    affinity=sum(1<<i for i in range(1,min(cores,16),2)) or 1
    kernel.SetProcessAffinityMask(pi.process,C.c_size_t(affinity)); kernel.ResumeThread(pi.thread)
    kernel.CloseHandle(pi.thread); kernel.CloseHandle(pi.process)
    STATE.write_text(json.dumps(dict(pid=pi.pid,app=str(app))))
    deadline=time.monotonic()+25
    while time.monotonic()<deadline:
        try:
            result=request('game.status')
            if result.get('game'): print(json.dumps(result)); return
        except Exception: pass
        time.sleep(.3)
    raise RuntimeError('PPSSPP did not boot; inspect its logs')

def main():
    p=argparse.ArgumentParser(); p.add_argument('action',choices=['run','stop','shot','status','press']);p.add_argument('value',nargs='?');a=p.parse_args()
    if a.action=='run': launch(Path(a.value).resolve())
    elif a.action=='stop':
        if STATE.exists():
            state=json.loads(STATE.read_text())
            # Only the PID launched by this harness, and only if still PPSSPP.
            cmd=f"$p=Get-Process -Id {int(state['pid'])} -ErrorAction SilentlyContinue; if($p -and $p.ProcessName -eq 'PPSSPPWindows64') {{ Stop-Process -Id $p.Id }}"
            subprocess.run(['pwsh','-NoProfile','-Command',cmd],check=True)
            STATE.unlink(); print('PPSSPP stopped')
    elif a.action=='shot':
        from pspctl import screenshot
        screenshot(a.value); print(a.value)
    elif a.action=='press':
        from pspctl import command
        buttons={'select':1,'start':8,'up':16,'right':32,'down':64,'left':128,
                 'ltrigger':256,'rtrigger':512,'triangle':4096,'circle':8192,'cross':16384,'square':32768}
        if a.value not in buttons: raise ValueError('Unsupported PSP button')
        print(command('button',index=buttons[a.value])['ack'])
    else: print(json.dumps(request('game.status')))
if __name__=='__main__': main()
